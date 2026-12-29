// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_xbox_live_test <ppc-carbon dir> <game/carbon/xbox_live.cpp>:
// Settings > Fixes > Hide Xbox Live Entries in NFS: Carbon (GitHub
// speedbreaker-carbon #14). The hook leaves an entry out of a menu by the
// place that adds it; the generated code must still be the one it was written
// for (a different XEX or recompiler config must fail here, not in a game):
//   1. the places that add an entry to a list: each adds the one it made just
//      before (its id and the hash of its text), each is the only one with its
//      return address, and no menu looks at the list's answer; the same for
//      Statistics, whose own function makes the entry and adds it;
//   2. an entry's constructor, and its deleting destructor, which the hook
//      calls instead of the list;
//   3. a menu's last position past the end: four visible rows, so two empty
//      rows after the last entry, for which the game takes the last entry;
//   4. the car shop's start: a kept position of 0, or none, becomes 1, past the
//      marketplace; the two functions that look the kept one up only read;
//   5. the hook asks for exactly these places, and for the setting; every
//      other entry goes to the original;
//   6. Quick Race's map: its list and its icons ask whether a race is locked,
//      and leave a locked one out; types 14 and 15 are the two races for Xbox
//      Live alone; a type or an area without a race is passed over; the map
//      starts with the type and the area it was left with;
//   7. Quick Race Options' Game Mode goes round through three values, the last
//      of them Xbox Live, in one function called from one place; the first,
//      Solo, is the game's default;
//   8. the buttons in My Cars, Challenge Series, Reward Cards and Photo Mode:
//      which tile of My Cars gives the prompt the marketplace's words, how the
//      game hides and shows a part, who makes the other three screens, and
//      that nothing but the hidden button goes through what the hooks leave out;
//   9. the main menu's own sign-in: it alone asks the function the hook answers
//      for, goes on the same way after a no, and the game says no itself from
//      the second time on; a sign-in by a press doesn't ask.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    int s_failed = 0;

    void Check(bool ok, const std::string& what)
    {
        if (!ok)
        {
            s_failed++;
            fprintf(stderr, "FAIL: %s\n", what.c_str());
        }
    }

    std::string Read(const std::filesystem::path& path)
    {
        std::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    size_t Count(const std::string& text, const std::string& needle)
    {
        size_t n = 0;
        for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
            n++;
        return n;
    }

    // Whether the asm comments `want` stand in `code` in this order.
    bool InOrder(const std::string& code, const std::vector<std::string>& want)
    {
        size_t at = 0;
        for (const std::string& w : want)
        {
            at = code.find("\t// " + w + "\n", at);
            if (at == std::string::npos)
                return false;
            at++;
        }
        return true;
    }

    std::string Without(const std::string& source)  // the code without its comments
    {
        std::string out;
        std::istringstream lines(source);
        std::string line;
        while (std::getline(lines, line))
            out += line.substr(0, line.find("//")) + "\n";
        return out;
    }

    // One entry: where, which menu's function, its id, its text's hash.
    struct Entry
    {
        const char* name;
        const char* function;
        uint32_t returnsTo;
        int id;
        uint32_t text;
    };
    constexpr Entry kEntries[] = {
        { "Custom Match", "sub_82642DB0", 0x82642F58, 5, 0xBD84501E },
        { "Quick Match", "sub_82642DB0", 0x82642FA8, 4, 0xCA4CF300 },
        { "Options' Xbox Live", "sub_8232F978", 0x8232FC04, 7, 0x9D85D5D8 },
        { "the car shop's Xbox Live Marketplace", "sub_826577B8", 0x8265782C, 5, 0x9304589F },
    };
    // Statistics' entries (sub_8267C858: the menu, text, id).
    constexpr Entry kStatistics[] = {
        { "Statistics' Leaderboard", "sub_8266F518", 0x8266F598, 4, 0x72459706 },
        { "Statistics' Xbox Live Player Stats", "sub_8266F518", 0x8266F5AC, 6, 0xFA4C8678 },
    };

    std::string Hex(uint32_t v)
    {
        char s[16];
        snprintf(s, sizeof(s), "0x%08X", v);
        return s;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "usage: carbon_xbox_live_test <ppc-carbon dir> <xbox_live.cpp>\n");
        return 2;
    }

    std::map<std::string, std::string> code;
    std::map<uint32_t, size_t> places;
    std::map<uint32_t, size_t> statistics;
    const std::set<std::string> wanted = { "sub_82642DB0", "sub_8232F978", "sub_826577B8", "sub_8266F518", "sub_8267C858", "sub_82642D00", "sub_82657638",
        "sub_8267C6D0", "sub_8230EC78", "sub_822FB9F0", "sub_823106B8", "sub_8230FFF0", "sub_823127F8", "sub_823815A0", "sub_822FACB8",
        "sub_8232C638", "sub_822ED778", "sub_822E8518", "sub_822EBA60", "sub_822ED468", "sub_822ED4F8", "sub_822ED588", "sub_82219FF0", "sub_8233E950",
        "sub_82670030", "sub_821FC8E0", "sub_82643540", "sub_821D3860",
        "sub_8265D358", "sub_822F7A60", "sub_82309DB0", "sub_8230A020", "sub_8230A210", "sub_82646490", "sub_8267B370", "sub_8232E728", "sub_82321690",
        "sub_8262E968", "sub_8266A580", "sub_823326A8" };
    std::map<uint32_t, size_t> lists, asked, modes, signIns;
    size_t direct = 0;
    const auto returns = [](const std::string& text, const std::string& call, std::map<uint32_t, size_t>& to) {
        for (size_t at = text.find(call); at != std::string::npos; at = text.find(call, at + 1))
        {
            const size_t lr = text.rfind("ctx.lr = 0x", at);
            if (lr != std::string::npos && at - lr < 32)
                to[uint32_t(std::stoul(text.substr(lr + 11, 8), nullptr, 16))]++;
        }
    };
    for (const auto& entry : std::filesystem::directory_iterator(argv[1]))
    {
        const std::string file = entry.path().filename().string();
        if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
            continue;
        const std::string text = Read(entry.path());
        returns(text, "\tsub_82313658(ctx, base);", places);
        returns(text, "\tsub_8267C858(ctx, base);", statistics);
        returns(text, "\tsub_822ED778(ctx, base);", lists);
        returns(text, "\tsub_82219AC0(ctx, base);", asked);
        returns(text, "\tsub_821FC8E0(ctx, base);", modes);
        returns(text, "\tsub_8262E968(ctx, base);", signIns);
        for (const char* own : { "\tsub_8265D358(ctx, base);", "\tsub_82309DB0(ctx, base);", "\tsub_8230A020(ctx, base);", "\tsub_8230A210(ctx, base);", "\tsub_8267B370(ctx, base);", "\tsub_8232E728(ctx, base);" })
            direct += Count(text, own);
        for (const std::string& name : wanted)
        {
            const size_t at = text.find("PPC_FUNC_IMPL(__imp__" + name + ") {");
            if (at == std::string::npos)
                continue;
            const size_t end = text.find("\n}\n", at);
            code[name] = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        }
    }
    for (const std::string& name : wanted)
        Check(!code[name].empty(), name + " is in the generated code");

    // 1. The places.
    for (const Entry& e : kEntries)
    {
        const std::string name = std::string(e.name) + ": ";
        const std::string& menu = code[e.function];
        const size_t at = menu.find("\tctx.lr = " + Hex(e.returnsTo) + ";\n\tsub_82313658(ctx, base);\n");
        Check(at != std::string::npos, name + "the menu adds it there");
        Check(places[e.returnsTo] == 1, name + "one call returns to " + Hex(e.returnsTo));
        if (at == std::string::npos)
            continue;
        // From the entry's allocation to the call.
        const size_t made = menu.rfind("\t// bl 0x821a3320\n", at);
        Check(made != std::string::npos, name + "the entry is new");
        const std::string block = menu.substr(made, at - made);
        const int32_t high = int32_t(e.text) >> 16;
        Check(InOrder(block, { "lis r4," + std::to_string(high), "li r5," + std::to_string(e.id), "ori r4,r4," + std::to_string(e.text & 0xFFFF),
            "bl 0x8230ec78", "mr r4,r3" }), name + "its text and its id");
        Check(Count(block, "\t// bl 0x") == 3, name + "nothing else is called in between");  // new, the constructor, the list
        // The answer (r3) is overwritten, not read.
        const std::string after = menu.substr(at, menu.find("\t// bl 0x", at + 60) - at);
        Check(InOrder(after, { "li r6,0", "li r5,0", "li r4,0", "li r3,152" }), name + "the next entry follows");
    }
    for (const Entry& e : kStatistics)
    {
        const std::string name = std::string(e.name) + ": ";
        const std::string& menu = code[e.function];
        const size_t at = menu.find("\tctx.lr = " + Hex(e.returnsTo) + ";\n\tsub_8267C858(ctx, base);\n");
        Check(at != std::string::npos, name + "the menu adds it there");
        Check(statistics[e.returnsTo] == 1, name + "one call returns to " + Hex(e.returnsTo));
        if (at == std::string::npos)
            continue;
        const size_t before = menu.rfind("\t// lis r4,", at);
        const std::string block = before == std::string::npos ? std::string() : menu.substr(before, at - before);
        Check(InOrder(block, { "lis r4," + std::to_string(int32_t(e.text) >> 16), "li r5," + std::to_string(e.id), "ori r4,r4," + std::to_string(e.text & 0xFFFF),
            "mr r3,r31", "bl 0x8267c858" }), name + "its text and its id");
        const std::string after = menu.substr(at, menu.find("\t// bl 0x8267c858", at + 60) - at);
        Check(InOrder(after, { "lis r4," + std::string(e.id == 4 ? "-1460" : "-172"), "mr r3,r31" }), name + "the next entry follows");
    }
    Check(InOrder(code["sub_8267C858"], { "mr r29,r3", "mr r31,r4", "mr r30,r5", "bl 0x821a3320", "mr r5,r30", "mr r4,r31", "bl 0x8230ec78", "mr r4,r3",
        "mr r3,r29", "bl 0x82313658" }), "Statistics' function makes an entry and adds it, no more");
    // 2. The entry.
    Check(InOrder(code["sub_8230EC78"], { "stw r5,48(r31)", "lis r10,-32248", "addi r10,r10,8208", "stw r10,0(r31)" }),
        "an entry: its id at +48, its functions at 0x82082010 (the first: sub_822FB9F0)");
    Check(InOrder(code["sub_822FB9F0"], { "mr r31,r3", "clrlwi r10,r4,31", "cmplwi cr6,r10,0", "beq cr6,0x822fba24", "bl 0x821a35e0" }),
        "an entry's destructor frees it when r4's lowest bit is set");
    // 3. Past the end.
    for (const char* menu : { "sub_82642D00", "sub_82657638", "sub_8267C6D0" })
        Check(InOrder(code[menu], { "addi r8,r1,88", "li r11,4", "stw r11,88(r1)", "bl 0x823126c8" }), std::string(menu) + ": the menu shows four rows");
    Check(InOrder(code["sub_823106B8"], { "lwz r10,44(r30)", "srawi r10,r10,1", "addze r22,r10", "li r25,4", "stw r25,60(r3)", "bl 0x823107f0" }),
        "the list ends in half as many empty rows (type 4)");
    Check(InOrder(code["sub_8230FFF0"], { "lwz r11,60(r4)", "cmpwi cr6,r11,4", "bne cr6,0x82310078", "lwz r11,56(r31)", "lwz r11,8(r11)", "addi r4,r11,-4" }),
        "an empty row's position is the last entry's");

    // 4. The car shop's start.
    const std::string& shop = code["sub_826577B8"];
    const size_t start = shop.find("\tctx.lr = 0x82657A14;\n\tPPC_CALL_INDIRECT_FUNC(ctx.ctr.u32);\n");
    Check(start != std::string::npos, "the car shop sets its position there");
    const size_t lookup = start == std::string::npos ? start : shop.rfind("\t// lwz r3,12(r30)\n", start);
    Check(lookup != std::string::npos && InOrder(shop.substr(lookup, start - lookup), { "lwz r3,12(r30)", "bl 0x823815a0", "bl 0x822facb8", "cmplwi cr6,r3,0",
        "beq cr6,0x826579ec", "lbz r11,4(r3)", "mr r11,r31", "clrlwi r4,r11,24", "cmpwi cr6,r4,0", "bne cr6,0x82657a00", "mr r4,r29", "lwz r11,0(r30)",
        "mr r3,r30", "lwz r11,12(r11)", "mtctr r11", "bctrl " }), "the kept position by the menu's name, 0 or none becomes 1");
    Check(InOrder(shop, { "li r29,1", "li r31,0" }) && Count(shop, "\t// li r29,") == 1 && Count(shop, "\t// li r31,") == 1, "r29 is 1 and r31 is 0 all the way");
    Check(InOrder(code["sub_823127F8"], { "mr r31,r3", "addi r3,r31,40", "bl 0x8230fff0", "lwz r11,32(r11)", "bctrl " }), "the function that sets a position");
    for (const char* reads : { "sub_823815A0", "sub_822FACB8" })
        Check(Count(code[reads], "PPC_STORE") == 0 && Count(code[reads], "\t// bl ") == 0 && Count(code[reads], "ctx.r1.") == 0,
            std::string(reads) + " writes nothing and calls nothing");

    // 5. The hook.
    const std::string hook = Without(Read(argv[2]));
    for (const Entry& e : kEntries)
        Check(Count(hook, " = " + Hex(e.returnsTo) + ";") == 1, std::string(e.name) + ": the hook's address");
    for (const Entry& e : kStatistics)
        Check(Count(hook, " = " + Hex(e.returnsTo) + ";") == 1, std::string(e.name) + ": the hook's address");
    Check(Count(hook, "kShopStart = 0x82657A14;") == 1, "the car shop's start: the hook's address");
    Check(Count(hook, " = 0x8") == std::size(kEntries) + std::size(kStatistics) + 5, "the hook knows no other place");
    Check(Count(hook, "return settings::GetBool(settings::Id::HideXboxLiveEntry);") == 1, "Hidden() is the setting");
    const size_t at = hook.find("PPC_FUNC(sub_82313658)\n{");
    Check(at != std::string::npos, "the hook overrides the list's function");
    const std::string body = at == std::string::npos ? std::string() : hook.substr(at, hook.find("\n}\n", at) - at);
    const size_t from = body.find("= uint32_t(ctx.lr);"),
        which = body.find("(from == kCustomMatch || from == kQuickMatch || from == kXboxLive || from == kMarketplace) && ctx.r4.u32"),
        setting = body.find("&& Hidden())"), it = body.find("ctx.r3.u64 = ctx.r4.u32;"),
        one = body.find("ctx.r4.u64 = 1;"), gone = body.find("sub_822FB9F0(ctx, base);"), leave = body.find("return;"),
        original = body.find("__imp__sub_82313658(ctx, base);");
    Check(from < which && which < setting && setting < it && it < one && one < gone && gone < leave && leave < original && original != std::string::npos,
        "the hook: where from, the setting, then the entry deleted and not added; the original for every other");
    const size_t own = hook.find("PPC_FUNC(sub_8267C858)\n{");
    Check(own != std::string::npos, "the hook overrides Statistics' function");
    const std::string second = own == std::string::npos ? std::string() : hook.substr(own, hook.find("\n}\n", own) - own);
    const size_t place = second.find("= uint32_t(ctx.lr);"), two = second.find("if ((from == kLeaderboard || from == kPlayerStats) && Hidden())"),
        none = second.find("return;"), all = second.find("__imp__sub_8267C858(ctx, base);");
    Check(place < two && two < none && none < all && all != std::string::npos, "Statistics: the two online entries aren't made, every other is");
    const size_t position = hook.find("PPC_FUNC(sub_823127F8)\n{");
    Check(position != std::string::npos, "the hook overrides the position's function");
    const std::string third = position == std::string::npos ? std::string() : hook.substr(position, hook.find("\n}\n", position) - position);
    const size_t back = third.find("= uint32_t(ctx.lr);"),
        rule = third.find("if (from == kShopStart && Hidden() && KeptPosition(ctx, base, ctx.r3.u32) == 0)\n        ctx.r4.u64 = 0;\n"),
        sets = third.find("__imp__sub_823127F8(ctx, base);");
    Check(back < rule && rule < sets && sets != std::string::npos, "the car shop starts on Performance without the marketplace too");

    // 6. Quick Race's map.
    // The code around a call: `before` asm comments before it, the rest after.
    const auto around = [&](const std::string& function, uint32_t returnsTo, const std::string& call, size_t before, size_t after) {
        const std::string& text = code[function];
        const size_t it = text.find("\tctx.lr = " + Hex(returnsTo) + ";\n\t" + call + "(ctx, base);\n");
        std::pair<std::string, std::string> parts;
        if (it == std::string::npos)
            return parts;
        size_t begin = it;
        for (size_t i = 0; i < before && begin != std::string::npos && begin; i++)
            begin = text.rfind("\t// ", begin - 1);
        size_t end = it;
        for (size_t i = 0; i < after && end != std::string::npos; i++)
            end = text.find("\t// ", end + 1);
        parts.first = text.substr(begin, it - begin);
        parts.second = text.substr(it, end == std::string::npos ? end : end - it);
        return parts;
    };
    const auto mapStart = around("sub_8232C638", 0x8232C950, "sub_822ED778", 10, 16);
    Check(lists[0x8232C950] == 1 && InOrder(mapStart.first, { "li r5,0", "lwz r11,-31572(r27)", "lwz r10,-31568(r28)", "mr r3,r31", "stw r11,212(r31)", "stw r10,220(r31)",
        "bl 0x822ed778" }), "the map starts with the type and the area it was left with, in its list");
    Check(InOrder(mapStart.second, { "lwz r5,-31568(r28)", "lwz r4,-31572(r27)", "bl 0x822eba60" }), "the icons follow, with the same two");
    Check(InOrder(code["sub_822EBA60"], { "bl 0x822e8518", "lwz r11,112(r31)", "lwz r3,12(r11)" }), "the first icon is read unchecked");
    const auto listAsks = around("sub_822ED778", 0x822EDDB4, "sub_82219AC0", 18, 5);
    Check(asked[0x822EDDB4] == 1 && InOrder(listAsks.first, { "li r7,26", "mr r6,r31", "addi r5,r1,204", "bl 0x82219ff0", "lwz r11,212(r20)", "cmpwi cr6,r11,-1",
        "lwz r10,204(r1)", "cmpw cr6,r10,r11", "bne cr6,0x822edf18", "li r7,0", "mr r6,r31", "addi r5,r1,112", "addi r4,r1,288", "bl 0x82219ac0" }),
        "the list: a race's type (26), then whether it is locked (0)");
    Check(InOrder(listAsks.second, { "lbz r11,112(r1)", "cmplwi cr6,r11,0", "bne cr6,0x822edf18" }), "the list leaves a locked race out");
    const auto iconAsks = around("sub_822E8518", 0x822E90D8, "sub_82219AC0", 7, 60);
    Check(asked[0x822E90D8] == 1 && InOrder(iconAsks.first, { "li r7,0", "mr r6,r31", "addi r5,r1,130", "addi r4,r1,192", "bl 0x82219ac0" }), "the icons ask whether a race is locked");
    Check(InOrder(iconAsks.second, { "lbz r29,130(r1)", "li r7,26", "bl 0x82219ff0", "clrlwi r11,r29,24", "cmplwi cr6,r11,0", "bne cr6,0x822e93b0" }), "a locked race has no icon");
    for (const char* steps : { "sub_822ED468", "sub_822ED4F8", "sub_822ED588" })
        Check(InOrder(code[steps], { "li r5,1", "li r4,0", "bl 0x822ed778", "cntlzw r11,r4", "li r5,0", "bl 0x822ed778" }), std::string(steps) + ": goes on while there is no race");
    const std::string& number = code["sub_82219FF0"];
    const size_t type = number.find("\nloc_8221A46C:\n");
    Check(number.find("\tcase 26:\n\t\tgoto loc_8221A46C;\n") != std::string::npos && type != std::string::npos
        && InOrder(number.substr(type, 200), { "mr r5,r31", "mr r4,r11", "bl 0x8221c828" }), "number 26 is the type");
    const std::string& names = code["sub_8233E950"];
    Check(names.find("\tcase 14:\n\t\tgoto loc_8233E9D8;\n\tcase 15:\n\t\tgoto loc_8233E9E4;\n") != std::string::npos
        && InOrder(names.substr(names.find("\nloc_8233E9D8:\n") == std::string::npos ? 0 : names.find("\nloc_8233E9D8:\n")),
            { "lis r3,9261", "ori r3,r3,40602", "blr ", "lis r3,28815", "ori r3,r3,37708", "blr " }), "types 14 and 15 are Pursuit Tag (0x242D9E9A) and Pursuit Knockout (0x708F934C)");
    Check(InOrder(code["sub_82670030"], { "li r7,22", "bl 0x82219ff0", "cmpwi cr6,r11,15", "beq cr6,0x82670218", "cmpwi cr6,r11,14", "beq cr6,0x82670218" }),
        "the game's own Statistics leave the two out");
    // 7. Game Mode.
    Check(modes.size() == 1 && modes[0x821F9F8C] == 1, "Game Mode's function is called from one place");
    Check(InOrder(code["sub_821FC8E0"], { "lis r11,-32058", "rlwinm r10,r5,2,0,29", "add r10,r5,r10", "lwz r11,19152(r11)", "rlwinm r10,r10,3,0,28", "lwz r11,212(r11)",
        "lwz r11,0(r11)", "add r11,r11,r10", "addis r11,r11,3", "addi r11,r11,-20312", "lbz r10,15(r11)", "add r10,r10,r4", "cmpwi cr6,r10,2", "ble cr6,0x821fc928",
        "li r10,0", "stb r10,15(r11)", "blr ", "cmpwi cr6,r10,0", "bge cr6,0x821fc934", "li r10,2", "stb r10,15(r11)", "blr " })
        && Count(code["sub_821FC8E0"], "\t// bl ") == 0, "Game Mode: 0 to 2, round, in the race type's settings");
    Check(InOrder(code["sub_82643540"], { "cmplwi cr6,r9,1", "blt cr6,0x826435fc", "beq cr6,0x826435e0", "cmplwi cr6,r9,3", "bge cr6,0x82643634", "lis r30,-1047",
        "ori r30,r30,8344" }), "2 is shown as Xbox Live (0xFBE92098)");
    Check(InOrder(code["sub_821D3860"], { "li r11,0", "stb r11,15(r3)" }), "0 is the game's default");
    // Their hooks.
    const auto hooked = [&](const std::string& name) {
        const size_t it = hook.find("PPC_FUNC(" + name + ")\n{");
        Check(it != std::string::npos, "the hook overrides " + name);
        return it == std::string::npos ? std::string() : hook.substr(it, hook.find("\n}\n", it) - it);
    };
    const auto inTurn = [](const std::string& text, const std::vector<std::string>& want) {
        size_t it = 0;
        for (const std::string& w : want)
        {
            it = text.find(w, it);
            if (it == std::string::npos)
                return false;
            it += w.size();
        }
        return true;
    };
    for (const char* place : { "kMapStart = 0x8232C950;", "kListAsks = 0x822EDDB4;", "kIconAsks = 0x822E90D8;", "kProfiles = 0x82C64AD0;" })
        Check(Count(hook, place) == 1, std::string("the hook's address: ") + place);
    const std::string list = hooked("sub_822ED778");
    Check(inTurn(list, { "if (uint32_t(ctx.lr) == kMapStart)", "const bool hides = Hidden();", "if (PPC_LOAD_U32(list + 212) == 0xFFFFFFFF && PPC_LOAD_U32(list + 220) == 0xFFFFFFFF)",
        "s_mapHides.store(hides, ", "__imp__sub_822ED778(ctx, base);" }), "the map takes the row over as it starts with all races, before its list");
    Check(inTurn(list, { "for (uint32_t raceType = 0; hides && raceType < kPursuitTag; raceType++)", "= GameModeOf(base, raceType);", "if (PPC_LOAD_U8(mode) == kGameModeXboxLive)",
        "PPC_STORE_U8(mode, kGameModeSolo);" }) && Count(hook, "kGameModeSolo = 0;") == 1, "a Game Mode left on Xbox Live goes back to Solo, but for the two online types");
    Check(inTurn(hooked("sub_82219AC0"), { "if ((from != kListAsks && from != kIconAsks) || !s_mapHides.load(", "__imp__sub_82219AC0(ctx, base);", "return;", "PPCContext c = ctx;",
        "__imp__sub_82219AC0(ctx, base);", "c.r1.u64 = c.r1.u32 - 0x100;", "c.r7.u64 = kRaceType;", "sub_82219FF0(c, base);", "== kPursuitTag || ", "== kPursuitKnockout)",
        "PPC_STORE_U8(locked, 1);" }), "in the list and among the icons the two online types count as locked; everywhere else the original");
    Check(inTurn(hooked("sub_821FC8E0"), { "__imp__sub_821FC8E0(ctx, base);", "Hidden() && PPC_LOAD_U8(GameModeOf(base, raceType.u32)) == kGameModeXboxLive)", "ctx.r4 = step;", "ctx.r5 = raceType;",
        "__imp__sub_821FC8E0(ctx, base);" }), "Game Mode goes past Xbox Live");

    // 8. The buttons in four more screens.
    const std::string& tiles = code["sub_8265D358"];
    const size_t car = tiles.find("\t// lwz r3,22872(r11)\n"), add = tiles.find("\nloc_8265D7E0:\n");
    Check(car < add && add != std::string::npos && InOrder(tiles.substr(0, car), { "mr r31,r3", "lwz r29,24(r31)", "lwz r4,28(r29)", "cmpwi cr6,r4,-1", "beq cr6,0x8265d7e0" }),
        "My Cars: the tile at +24, its car at +28, -1 for the one that adds a car");
    Check(InOrder(tiles.substr(car, add - car), { "lis r5,27532", "lis r4,23274", "lwz r3,-28(r31)", "ori r5,r5,44092", "ori r4,r4,26242", "bl 0x822fa298", "lis r4,-32331", "ori r4,r4,30782",
        "bl 0x822f7a60", "cmplwi cr6,r3,0", "lwz r11,28(r3)", "rlwinm r11,r11,0,0,30", "oris r11,r11,576", "stw r11,28(r3)" }),
        "a car: Y's words (0x5AEA6682) are Delete Car (0x6B8CAC3C); a part is shown by its flags, 0x02400000 without 1");
    Check(InOrder(tiles.substr(add), { "lis r5,-8461", "lis r4,23274", "lwz r3,-28(r31)", "ori r5,r5,44273", "ori r4,r4,26242", "bl 0x822fa298", "lis r4,-32331", "ori r4,r4,30782", "bl 0x822f7a60",
        "lis r11,576", "cmplwi cr6,r3,0", "ori r30,r11,1", "lwz r11,28(r3)", "or r11,r11,r30", "stw r11,28(r3)" }),
        "the other: Y's words are Xbox Live Marketplace (0xDEF3ACF1); the same part is hidden, 0x02400001");
    Check(InOrder(code["sub_822F7A60"], { "mr r31,r4", "cmplwi cr6,r3,0", "beq cr6,0x822f7ac0", "bl 0x822fddf0", "bl 0x8238e1c0", "lwz r3,88(r1)", "li r3,0", "blr " }), "a part by the screen's name and its own, or 0");
    struct Screen { const char* maker; const char* constructor; };
    for (const Screen& s : { Screen{ "sub_82309DB0", "bl 0x82646330" }, Screen{ "sub_8230A020", "bl 0x82684ca8" }, Screen{ "sub_8230A210", "bl 0x82302180" } })
        Check(InOrder(code[s.maker], { "mr r31,r3", "bl 0x821a3320", "cmplwi cr6,r3,0", "mr r4,r31", s.constructor, "blr ", "li r3,0", "blr " }) && Count(code[s.maker], "\t// bl ") == 2,
            std::string(s.maker) + " makes a screen and answers it, or 0");
    Check(direct == 0, "these functions are only called through the game's tables");
    Check(InOrder(code["sub_82646490"], { "lis r11,-15079", "mr r31,r4", "ori r11,r11,49096", "cmplw cr6,r31,r11", "bgt cr6,0x826464ec", "lis r11,-15079", "ori r11,r11,49088", "cmplw cr6,r31,r11",
        "bge cr6,0x82646534", "bl 0x8230d7d8", "addi r3,r30,40", "bl 0x823158b0" }) && Count(hook, "kPressedX = 0xC519BFC3;") == 1, "Challenge Series hands the buttons (0xC519BFC0 to C8) to its grid");
    Check(InOrder(code["sub_82321690"], { "cmplwi cr6,r4,11", "lwz r11,152(r11)" }) && InOrder(code["sub_8267B370"], { "lwz r11,4(r3)", "cmpwi cr6,r11,0", "cmpwi cr6,r11,2", "stw r11,16(r3)", "stb r11,160(r3)",
        "b 0x82321080", "stb r10,160(r3)", "b 0x82321080" }) && Count(code["sub_8267B370"], "\t// bl ") == 0, "Reward Cards' Y goes between its two pages, no more");
    Check(InOrder(code["sub_8232E728"], { "lwz r11,4(r31)", "cmpwi cr6,r11,0", "bne cr6,0x8232e768", "bl 0x8262e810", "li r4,8", "li r4,6", "bl 0x82322200" }) && Count(code["sub_8232E728"], "\t// bl ") == 2,
        "Photo Mode's Y asks whether someone is signed in and goes on, no more");
    // Their hooks.
    const std::string part = hook.substr(hook.find("bool HidePart(") == std::string::npos ? 0 : hook.find("bool HidePart("), 800);
    Check(inTurn(part, { "PPCContext c = ctx;", "c.r1.u64 = c.r1.u32 - 0x100;", "c.r3.u64 = PPC_LOAD_U32(screen + 12);", "c.r4.u64 = name;", "sub_822F7A60(c, base);", "if (!part)", "return false;",
        "= PPC_LOAD_U32(part + 28);", "if (bool(flags & 1) != hide)", "PPC_STORE_U32(part + 28, (flags & ~1u) | (hide ? 0x02400001 : 0x02400000));", "return true;" }), "a part is hidden and shown as the game does it, and only when that is a change");
    Check(inTurn(hooked("sub_8265D358"), { "const uint32_t tiles = ctx.r3.u32;", "__imp__sub_8265D358(ctx, base);", "const bool add = PPC_LOAD_U32(PPC_LOAD_U32(tiles + 24) + 28) == 0xFFFFFFFF;",
        "HidePart(ctx, base, tiles - 40, kMarketplacePrompt, add && Hidden());" }), "My Cars: the prompt is hidden on the tile that adds a car, and shown on a car");
    struct Made { const char* function; const char* flag; const char* prompt; };
    for (const Made& m : { Made{ "sub_82309DB0", "s_challengeHides", "kLeaderboardPrompt" }, Made{ "sub_8230A020", "s_rewardsHide", "kExclusivePrompt" } })
        Check(inTurn(hooked(m.function), { std::string("__imp__") + m.function + "(ctx, base);", "const uint32_t screen = ctx.r3.u32;",
            std::string(m.flag) + " = screen && Hidden() && HidePart(ctx, base, screen, " + m.prompt + ");" }), std::string(m.function) + ": the prompt is hidden as the screen is made, each time anew");
    Check(inTurn(hooked("sub_8230A210"), { "__imp__sub_8230A210(ctx, base);", "const uint32_t screen = ctx.r3.u32;", "screen && Hidden() && ", "\"FePhotoMode.fng\") == 0;", "HidePart(ctx, base, screen, kTakePhotoWords)",
        "HidePart(ctx, base, screen, kTakePhotoButton)", "s_photoHides = hides;" }), "Photo Mode: the words and the button, not in the view of a crew member's car");
    Check(inTurn(hooked("sub_82646490"), { "if (ctx.r4.u32 == kPressedX && s_challengeHides)\n        return;\n", "__imp__sub_82646490(ctx, base);" }), "Challenge Series: X alone, and only while its prompt is hidden");
    Check(inTurn(hooked("sub_8267B370"), { "if (!s_rewardsHide)\n        __imp__sub_8267B370(ctx, base);" }) && inTurn(hooked("sub_8232E728"), { "if (!s_photoHides)\n        __imp__sub_8232E728(ctx, base);" }),
        "Reward Cards and Photo Mode: Y, only while its prompt is hidden");

    // 9. The main menu's own sign-in.
    Check(signIns.size() == 1 && signIns.count(0x8266A5A4) == 1, "only the main menu asks whether to sign in by itself");
    Check(InOrder(code["sub_8266A580"], { "lwz r11,4(r31)", "cmpwi cr6,r11,0", "bl 0x8262e968", "clrlwi r11,r3,24", "cmplwi cr6,r11,0", "beq cr6,0x8266a5cc", "li r4,0", "bl 0x82332478", "li r5,2",
        "bl 0x82320cd0", "lis r11,-32244" }) && code["sub_8266A580"].find("\nloc_8266A5CC:\n\t// lis r11,-32244\n") != std::string::npos,
        "the main menu: after a no it goes on where it goes on after a yes, without the sign-in screen (of kind 0)");
    Check(InOrder(code["sub_8262E968"], { "lis r31,-32058", "lbz r11,22732(r31)", "cmplwi cr6,r11,0", "bne cr6,0x8262e9dc", "li r3,1", "b 0x8262e9e0", "li r3,0", "li r11,1", "stb r11,22732(r31)", "blr " }),
        "the game's own answer: no from the second time on");
    Check(InOrder(code["sub_823326A8"], { "lwz r11,8(r31)", "cmpwi cr6,r11,0", "bne cr6,0x8233280c", "li r4,15000", "li r4,15007", "lwz r11,212(r31)", "cmpwi cr6,r11,0", "beq cr6,0x82332788", "li r5,0", "li r4,15007" }),
        "the sign-in screen of kind 0 alone looks at the name's numbers 15000 and 15007, and sets the second to 0 before it tries");
    Check(inTurn(hooked("sub_8262E968"), { "std::getenv(\"NFSMW_XBOX_LIVE_SIGN_IN\")", "__imp__sub_8262E968(ctx, base);", "if (!gamesOwn)\n        ctx.r3.u64 = 0;" }) && Count(hooked("sub_8262E968"), "Hidden()") == 0,
        "the answer is no, whether the entries are hidden or not");

    if (s_failed)
        return fprintf(stderr, "%d failed\n", s_failed), 1;
    printf("carbon_xbox_live_test: ok\n");
    return 0;
}
