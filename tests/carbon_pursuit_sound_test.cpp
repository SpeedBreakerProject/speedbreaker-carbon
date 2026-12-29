// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_pursuit_sound_test <ppc-carbon dir> <game/carbon/pursuit_sound.cpp>:
// the moment in NFS: Carbon when the player's pursuit is over while another
// driver's goes on (GitHub speedbreaker-carbon #12; game/carbon/
// pursuit_sound.h). The generated code must still be the one the hooks were
// written for (a different XEX or recompiler config must fail here, not in a
// game):
//   1. the music's two states read the pursuit's byte +276 unchecked, and only
//      below the speed the hook puts there; at that speed they go where they
//      go without a pursuit, and read the player's speed for nothing else that
//      this speed would change;
//   2. the radio's state reads the pursuit's fields unchecked, with its other
//      ways out before the first read, and does nothing with it but read;
//   3. what the two fields hold (pursuits, the player's and another), and when
//      the status is 3;
//   4. the rules, and the hooks that go by them.
#include <game/carbon/pursuit_sound.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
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

    using Lines = std::vector<std::string>;

    // The asm comments of a generated function, one instruction a line.
    Lines Asm(const std::string& body)
    {
        Lines out;
        std::istringstream lines(body);
        std::string line;
        while (std::getline(lines, line))
        {
            const size_t c = line.find("// ");
            if (c == std::string::npos || line.find_first_not_of('\t') != c)
                continue;
            std::string insn = line.substr(c + 3);
            while (!insn.empty() && (insn.back() == ' ' || insn.back() == '\r'))
                insn.pop_back();
            out.push_back(insn);
        }
        return out;
    }

    // Where `want` stands, one instruction right after the other; npos: nowhere.
    size_t Find(const Lines& code, const Lines& want, size_t from = 0)
    {
        for (size_t i = from; i + want.size() <= code.size(); i++)
        {
            size_t n = 0;
            while (n < want.size() && code[i + n] == want[n])
                n++;
            if (n == want.size())
                return i;
        }
        return std::string::npos;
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
}

int main(int argc, char** argv)
{
    namespace pursuit = game::carbon_pursuit;
    if (argc < 3)
    {
        fprintf(stderr, "usage: carbon_pursuit_sound_test <ppc-carbon dir> <pursuit_sound.cpp>\n");
        return 2;
    }

    std::map<std::string, Lines> code;
    const std::set<std::string> wanted = { "sub_8256B800", "sub_8256C028", "sub_82561B18", "sub_82551248", "sub_82550898", "sub_821518D8", "sub_821520E0", "sub_82A9DEA8" };
    for (const auto& entry : std::filesystem::directory_iterator(argv[1]))
    {
        const std::string file = entry.path().filename().string();
        if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
            continue;
        const std::string text = Read(entry.path());
        for (const std::string& name : wanted)
        {
            const size_t at = text.find("PPC_FUNC_IMPL(__imp__" + name + ") {");
            if (at == std::string::npos)
                continue;
            const size_t end = text.find("\n}\n", at);
            code[name] = Asm(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
        }
    }
    for (const std::string& name : wanted)
        Check(!code[name].empty(), name + " is in the generated code");

    auto lines = [](const Lines& in, const std::string& part) {
        size_t n = 0;
        for (const std::string& line : in)
            n += line.find(part) != std::string::npos;
        return n;
    };
    auto has = [](const Lines& in, const Lines& want) { return Find(in, want) != std::string::npos; };

    // 1. The music. (0x82FF3200 is lis -32001, 12800; 0x8205E854 is lis
    // -32250, -6060, which the first state reaches as -6016 - 44.)
    static_assert(pursuit::kPursuit == (uint32_t(-32001) << 16) + 12800);
    static_assert(pursuit::kMusicSlow == (uint32_t(-32250) << 16) - 6060);
    const Lines& first = code["sub_8256B800"];
    const Lines& second = code["sub_8256C028"];
    Check(has(first, { "lis r11,-32001", "mr r31,r3", "lwz r28,12800(r11)" }), "8256B800: r28 is the pursuits' sound, r31 the music");
    Check(has(second, { "lis r11,-32001", "mr r31,r3", "lwz r28,12800(r11)" }), "8256C028: r28 is the pursuits' sound, r31 the music");
    Check(has(first, { "addi r30,r11,-6016" }) && has(second, { "lis r11,-32250", "lfs f13,36(r31)", "addi r30,r11,-6060" }), "both states' constants");
    Check(has(first, { "lfs f11,64(r31)", "lfs f13,-44(r30)", "fmuls f13,f11,f13", "lfs f0,260(r28)", "fcmpu cr6,f0,f13", "bge cr6,0x8256bab0",
                         "lwz r11,312(r28)", "lbz r11,276(r11)" }),
        "8256B800 asks the player's pursuit, unchecked, below an eighth of the scale");
    Check(has(first, { "fcmpu cr6,f0,f13", "bge cr6,0x8256bb48", "lwz r11,464(r28)", "cmpwi cr6,r11,1", "bne cr6,0x8256bb48" }),
        "8256B800: with that speed, and with status 3, the same way on");
    Check(lines(first, "260(r28)") == 1, "8256B800 reads the speed for nothing else");
    Check(has(second, { "lfs f13,64(r31)", "lfs f0,0(r30)", "fmuls f0,f13,f0", "lfs f13,260(r28)", "fcmpu cr6,f13,f0", "bge cr6,0x8256c210",
                          "lwz r11,312(r28)", "lbz r11,276(r11)" }),
        "8256C028 asks the player's pursuit, unchecked, below an eighth of the scale (#12's crash)");
    Check(has(second, { "lwz r11,312(r28)", "cmplwi cr6,r11,0", "beq cr6,0x8256c230" }), "8256C028 checks the pursuit for its next question");
    Check(lines(second, "260(r28)") == 2 && has(second, { "lfs f13,64(r31)", "lfs f0,-1044(r30)", "fmuls f0,f13,f0", "lfs f13,260(r28)", "fcmpu cr6,f13,f0" }),
        "8256C028 reads the speed once more, against a higher mark (0.8 of the scale)");

    // 2. The radio.
    const Lines& radio = code["sub_82561B18"];
    Check(has(radio, { "lwz r28,12800(r11)", "lwz r11,464(r28)", "lwz r23,312(r28)", "cmpwi cr6,r11,2", "bne cr6,0x82561b5c" }), "the radio's pursuit is r23; status 2 leaves");
    Check(has(radio, { "lwz r11,212(r28)", "cmplwi cr6,r11,0", "beq cr6,0x82562108" }), "without a speaker it leaves");
    Check(has(radio, { "lwz r11,464(r28)", "cmpwi cr6,r11,1", "bne cr6,0x82561ba4" }), "status 1 leaves");
    Check(has(radio, { "lwz r31,80(r28)", "lwz r11,84(r28)" }), "the police cars");
    Check(has(radio, { "lwz r11,312(r28)", "lwz r10,44(r24)", "lwz r11,284(r11)" }), "it reads the pursuit's field +284, unchecked");
    size_t reads = 0, others = 0;
    for (const std::string& line : radio)
        if (line.find("r23") != std::string::npos && line != "lwz r23,312(r28)")
            (line.find("(r23)") != std::string::npos && line[0] == 'l' ? reads : others)++;
    Check(reads == 5 && others == 0, "the radio only reads fields of that pursuit (" + std::to_string(reads) + " reads, " + std::to_string(others) + " others)");

    // 3. The two fields and the status. (The class's name "AIPursuit" is at
    // lis -32250, 21608, the list of all pursuits at lis -32000, -8928.)
    Check(has(code["sub_82A9DEA8"], { "lis r11,-32250", "addi r3,r1,80", "addi r4,r11,21608" }) && has(code["sub_82A9DEA8"], { "addi r9,r8,8416" }),
        "the class AIPursuit is made by 821520E0");
    Check(has(code["sub_821520E0"], { "bl 0x821518d8" }) && has(code["sub_821518D8"], { "lis r11,-32000", "addi r4,r1,96", "addi r3,r11,-8928", "bl 0x8215ed58" }),
        "its constructor joins the list of all pursuits");
    const Lines& search = code["sub_82551248"];
    Check(has(search, { "addi r27,r11,-8928", "lwz r11,12(r27)" }) && has(search, { "lwz r29,0(r28)", "lwz r11,208(r29)", "cmplwi cr6,r11,0", "beq cr6,0x82551324", "lwz r3,44(r11)" }),
        "the search goes through that list, by the chased car");
    Check(lines(search, "stw r29,312(r31)") == 1 && lines(search, "stw r29,316(r31)") == 2 && lines(search, "stw r23,312(r31)") == 2,
        "one field for the player's pursuit, one for another");
    Check(has(search, { "cmpwi cr6,r11,0", "bne cr6,0x8255150c", "stw r23,312(r31)", "lwz r11,-20676(r24)", "stw r11,552(r31)", "stw r10,464(r31)" }) && lines(search, "li r10,2") == 1,
        "none of the player's at a tick: status 2");
    Check(has(code["sub_82550898"], { "stw r10,264(r31)", "lwz r11,-20676(r11)", "stw r11,504(r31)", "lwz r11,268(r31)", "cntlzw r11,r11", "rlwinm r11,r11,27,31,31", "xori r11,r11,1",
                                        "addi r11,r11,2", "stw r11,416(r31)" }),
        "the player's is removed (fields counted from +48 here): status 2, or 3 with another one");

    // 4. The rules and the hooks.
    using namespace pursuit;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check(MusicAsksNobody(1, 0, kOthersOnly, 3.0f, 12.5f), "music: standing in the hiding spot, the player's pursuit over, another one not");
    Check(!MusicAsksNobody(1, 0x40001000, 0, 3.0f, 12.5f), "music: the player's pursuit goes on");
    Check(!MusicAsksNobody(1, 0, kOthersOnly, 12.5f, 12.5f) && !MusicAsksNobody(1, 0, kOthersOnly, 60.0f, 12.5f), "music: from that speed on it doesn't ask");
    Check(!MusicAsksNobody(1, 0, kCooldown, 3.0f, 12.5f) && !MusicAsksNobody(0, 0, kOthersOnly, 3.0f, 12.5f), "music: the cooldown, no pursuits' sound");
    Check(!MusicAsksNobody(1, 0, kOthersOnly, nan, 12.5f) && !MusicAsksNobody(1, 0, kOthersOnly, 3.0f, nan), "music: a NaN isn't below");
    Check(RadioAsksNobody(1, 0, kOthersOnly, 1, true) && RadioAsksNobody(1, 0, 0, 1, true), "radio: the player's pursuit over, another one not");
    Check(!RadioAsksNobody(1, 0x40001000, 0, 1, true) && !RadioAsksNobody(1, 0, kSearching, 1, true) && !RadioAsksNobody(1, 0, kCooldown, 1, true) &&
            !RadioAsksNobody(1, 0, kOthersOnly, 0, true) && !RadioAsksNobody(1, 0, kOthersOnly, 1, false) && !RadioAsksNobody(0, 0, kOthersOnly, 1, true),
        "radio: everything that leaves before the first read stays the game's");

    const std::string hook = Without(Read(argv[2]));
    for (const char* want : { "PPC_FUNC(sub_8256B800)\n{\n    Music(ctx, base, __imp__sub_8256B800);\n}", "PPC_FUNC(sub_8256C028)\n{\n    Music(ctx, base, __imp__sub_8256C028);\n}",
             // The music: asked with the game's own values; the speed it needs is put in for that one call.
             "std::bit_cast<float>(PPC_LOAD_U32(ctx.r3.u32 + pursuit::kMusicScale)) * std::bit_cast<float>(PPC_LOAD_U32(pursuit::kMusicSlow));",
             "        if (!Guard() || !it || !pursuit::MusicAsksNobody(it, PPC_LOAD_U32(it + pursuit::kPlayers), PPC_LOAD_U32(it + pursuit::kStatus),\n"
             "                std::bit_cast<float>(speed), slow))\n            return state(ctx, base);",
             "        PPC_STORE_U32(it + pursuit::kSpeed, enough);\n        state(ctx, base);\n"
             "        if (PPC_LOAD_U32(pursuit::kPursuit) == it && PPC_LOAD_U32(it + pursuit::kSpeed) == enough)\n            PPC_STORE_U32(it + pursuit::kSpeed, speed);",
             // The radio: left out where it would ask.
             "PPC_FUNC(sub_82561B18)\n{\n    const uint32_t it = PPC_LOAD_U32(pursuit::kPursuit);\n    const AsAtTheCrash test(base, it, true);\n"
             "    if (Guard() && it && pursuit::RadioAsksNobody(it, PPC_LOAD_U32(it + pursuit::kPlayers), PPC_LOAD_U32(it + pursuit::kStatus),\n"
             "            PPC_LOAD_U32(it + pursuit::kRadio), PPC_LOAD_U32(it + pursuit::kCars) != PPC_LOAD_U32(it + pursuit::kCarsEnd)))\n"
             "        return Say(\"radio\");\n    __imp__sub_82561B18(ctx, base);\n}",
             "Env(\"NFSMW_PURSUIT_GUARD\", 1) != 0", "Env(\"NFSMW_TEST_NO_CHASER\", 0)" })
        Check(hook.find(want) != std::string::npos, std::string("the hook has: ") + want);

    if (s_failed)
        return 1;
    printf("carbon_pursuit_sound_test: ok (%zu + %zu + %zu instructions read)\n", first.size(), second.size(), radio.size());
    return 0;
}
