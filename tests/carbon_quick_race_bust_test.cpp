// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_quick_race_bust_test <ppc-carbon dir> <game/carbon/quick_race_bust.cpp>:
// NFS: Carbon, busted in a Quick Race with cops (game/carbon/quick_race_bust.h).
//   1. The rules: the arrest's NIS, a Quick Race with cops (not Career, not a
//      Challenge Series race), B kept on the arrest pause's main menu only;
//      the attribute hash names the race's getters' keys.
//   2. The generated code still matches what the header names (a different
//      XEX or recompiler config must fail here, not in a game):
//      - the end of an NIS: the arrest (+772 == 2, +1018), the keys 3042
//        (free roam: EQuitToFE(11)) and 3016 (Challenge Series: EShowResults),
//        the prologue's "1.escape", then EPause(0, 1);
//      - EPause keeps its player and force and fires them into
//        HandlePauseRequest, whose type 0 makes the FEPauseStateManager
//        (204 bytes, vtable 0x82082570, state +4 = 0);
//      - PAD_BACK goes to the deepest state manager's slot 31, and the pause
//        manager's B leaves the pause from its main state (0);
//      - the race status (0x82C64D90): Career is context 3 at +27528, the race
//        at +27532; GetCopsInRace and the Challenge Series getter read flags
//        0x800 and 0x8000 or their attributes; SetCopsInRace is called only by
//        the Quick Race build (sub_82591E80).
//   3. The hook file overrides those functions and uses the header's rules.
// Build by hand: c++ -std=c++20 -O2 -I runtime tests/carbon_quick_race_bust_test.cpp -o /tmp/carbon_quick_race_bust_test
#include <game/carbon/quick_race_bust.h>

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

    using namespace game::carbon_bust;

    void Rules()
    {
        Check(ArrestNis(2, 0), "the arrest's NIS");
        Check(!ArrestNis(2, 1), "the arrest's NIS with its skip byte: not ours");
        Check(!ArrestNis(1, 0) && !ArrestNis(3, 0), "other NIS types: not ours");
        for (uint32_t context = 0; context < 8; context++)
            Check(QuickRaceWithCops(true, context, false, true) == (context != 3),
                "context " + std::to_string(context) + ": a race with cops counts unless it is Career (3)");
        Check(!QuickRaceWithCops(false, 0, false, true), "no race (free roam): not ours");
        Check(!QuickRaceWithCops(true, 0, true, true), "a Challenge Series race: the game ends it (EShowResults)");
        Check(!QuickRaceWithCops(true, 0, false, false), "Cops Off: unchanged");
        Check(KeepMenu(true, 0), "the arrest pause's main menu keeps B");
        for (uint32_t state = 1; state < 12; state++)
            Check(!KeepMenu(true, state), "state " + std::to_string(state) + " (Options, Photo...): B is the game's");
        Check(!KeepMenu(false, 0), "any other pause: B is the game's");
        Check(AttribHash("CopsInRace") == 0x3918E889u, "the attribute hash is the game's (CopsInRace)");
        Check(AttribHash("ChallengeSeriesRace") == 0x1C650104u, "ChallengeSeriesRace");
        Check(AttribHash("DDayRace") == 0x8CB01ABFu, "DDayRace (flag 0x10)");
        Check(kRaceStatus == 0x82C60000u + 19856, "the race status pointer (lis -32058, 19856)");
        Check(kRaceContext == 27528 && kRaceParams == 27532, "the race status' context and race");
    }

    // The asm comments of the named functions in the generated code, one
    // instruction per line ("lbz r4,12(r30)"); and how many times an
    // instruction appears anywhere in it.
    std::map<std::string, std::vector<std::string>> LoadFunctions(const std::filesystem::path& ppc, const std::set<std::string>& names,
        const std::string& countInsn, int& count, std::string& countIn)
    {
        std::map<std::string, std::vector<std::string>> found;
        const std::string needle = "\t// " + countInsn + "\n";
        for (const auto& entry : std::filesystem::directory_iterator(ppc))
        {
            const std::string file = entry.path().filename().string();
            if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
                continue;
            const std::string text = Read(entry.path());
            for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
            {
                count++;
                const size_t head = text.rfind("PPC_FUNC_IMPL(__imp__", at);
                if (head != std::string::npos)
                    countIn = text.substr(head + 21, 12);
            }
            for (const std::string& name : names)
            {
                const std::string head = "PPC_FUNC_IMPL(__imp__" + name + ") {";
                const size_t at = text.find(head);
                if (at == std::string::npos)
                    continue;
                const size_t end = text.find("\n}\n", at);
                const std::string body = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
                std::vector<std::string> asmLines;
                std::istringstream lines(body);
                std::string line;
                while (std::getline(lines, line))
                {
                    const size_t c = line.find("// ");
                    if (c != std::string::npos && line.find_first_not_of('\t') == c)
                    {
                        std::string insn = line.substr(c + 3);
                        while (!insn.empty() && insn.back() == ' ')
                            insn.pop_back();
                        asmLines.push_back(insn);
                    }
                }
                found[name] = asmLines;
            }
        }
        return found;
    }

    bool Has(const std::vector<std::string>& f, const std::string& insn)
    {
        for (const std::string& l : f)
            if (l == insn)
                return true;
        return false;
    }

    // `first` and then `second` within `within` instructions.
    bool Then(const std::vector<std::string>& f, const std::string& first, const std::string& second, size_t within = 4)
    {
        for (size_t i = 0; i < f.size(); i++)
            if (f[i] == first)
                for (size_t j = i + 1; j < f.size() && j <= i + within; j++)
                    if (f[j] == second)
                        return true;
        return false;
    }

    std::string Lis(const std::string& r, uint32_t v)
    {
        return "lis " + r + "," + std::to_string(int16_t((v + 0x8000) >> 16));
    }
    std::string Ori(const std::string& r, uint32_t v)
    {
        return "ori " + r + "," + r + "," + std::to_string(v & 0xFFFF);
    }
    std::string LisHi(const std::string& r, uint32_t v)  // lis for a value made with ori (no carry)
    {
        return "lis " + r + "," + std::to_string(int16_t(v >> 16));
    }
    std::string Addi(const std::string& d, const std::string& s, uint32_t v)  // the low half lis+addi make
    {
        return "addi " + d + "," + s + "," + std::to_string(int16_t(v & 0xFFFF));
    }

    void Generated(const std::filesystem::path& ppc)
    {
        const std::set<std::string> names = { "sub_8253A258", "sub_824310C8", "sub_82431160", "sub_82300140", "sub_82326668",
            "sub_82326890", "sub_82321648", "sub_8230D7D8", "sub_823C2A10", "sub_823C2BC0", "sub_821F3718", "sub_821F4318",
            "sub_82408E18", "sub_82591E80" };
        int setCops = 0;
        std::string setCopsIn;
        auto fn = LoadFunctions(ppc, names, "bl 0x823c78c8", setCops, setCopsIn);
        bool all = true;
        for (const std::string& n : names)
        {
            Check(fn.count(n) == 1, n + " is in the generated code");
            all = all && fn.count(n) == 1;
        }
        if (!all)
            return;

        // The end of an NIS.
        const auto& nis = fn["sub_8253A258"];
        Check(Then(nis, "lwz r11," + std::to_string(kNisType) + "(r31)", "cmpwi cr6,r11," + std::to_string(kArrestNis), 3) &&
                  Has(nis, "lbz r10," + std::to_string(kNisSkip) + "(r31)"),
            "the arrest: NIS type +772 == 2 and the byte +1018");
        Check(Has(nis, "li r4,3042") && Then(nis, "li r4,11", "bl 0x824343a8", 2), "free roam (3042): EQuitToFE(11)");
        Check(Has(nis, "li r4,3016") && Has(nis, "li r4,16018") && Has(nis, Lis("r11", 0x8208F720)) &&
                  Has(nis, Addi("r11", "r11", 0x8208F720)),
            "a Challenge Series race (3016): 16018, then EShowResults (vtable 0x8208F720)");
        Check(Has(nis, Lis("r11", 0x8207BE78)) && Has(nis, Addi("r4", "r11", 0x8207BE78)) && Has(nis, "lwz r10,27528(r11)") &&
                  Has(nis, "lwz r3,27532(r11)"),
            "the prologue's \"1.escape\" (a Career race) is left alone");
        Check(Then(nis, "li r5,1", "li r4,0", 1) && Then(nis, "li r4,0", "bl 0x824310c8", 1),
            "any other race: EPause(0, 1), the pause menu, forced");

        Check(Has(fn["sub_824310C8"], "stw r4,8(r31)") && Has(fn["sub_824310C8"], "stb r5,12(r31)"),
            "EPause keeps its player (+8) and force (+12)");
        const auto& fire = fn["sub_82431160"];
        Check(Has(fire, "lwz r6,8(r31)") && Has(fire, "lbz r5,12(r31)") && Then(fire, "li r4,0", "bl 0x82300140", 4),
            "EPause fires HandlePauseRequest(0, force, player)");
        Check(Has(fn["sub_82300140"], "cmplwi cr6,r28,8") && Has(fn["sub_82300140"], "bl 0x82326668"),
            "HandlePauseRequest's type 0 makes the pause manager");
        const auto& make = fn["sub_82326668"];
        Check(Then(make, "li r3,204", "bl 0x821a3320", 1) && Has(make, Lis("r11", 0x82082570)) &&
                  Has(make, Addi("r8", "r11", 0x82082570)) && Has(make, "stw r11,4(r3)"),
            "FEPauseStateManager: 204 bytes, vtable 0x82082570, state +4 = 0");
        const auto& back = fn["sub_82326890"];
        Check(Then(back, "lwz r11," + std::to_string(kPauseState) + "(r3)", "cmpwi cr6,r11,0", 1) &&
                  Then(back, "li r10,3", "stw r10,24(r3)", 2) && Has(back, "b 0x823223c8"),
            "the pause manager's B leaves the pause from its main state (0)");
        Check(Has(fn["sub_82321648"], "lwz r11,176(r3)") && Has(fn["sub_82321648"], "lwz r11,124(r11)"),
            "PAD_BACK goes to the deepest state manager's slot 31 (+124)");
        Check(Then(fn["sub_8230D7D8"], Ori("r10", 0x911AB364), "bl 0x82321648", 4) && Has(fn["sub_8230D7D8"], LisHi("r10", 0x911AB364)),
            "the front end sends PAD_BACK (0x911AB364) there");

        // The race.
        Check(Has(fn["sub_823C2A10"], "rlwinm r3,r11,21,31,31") && Has(fn["sub_823C2A10"], LisHi("r4", AttribHash("CopsInRace"))) &&
                  Has(fn["sub_823C2A10"], Ori("r4", AttribHash("CopsInRace"))),
            "GetCopsInRace: flag 0x800, else CopsInRace");
        Check(Has(fn["sub_823C2BC0"], "rlwinm r3,r11,17,31,31") &&
                  Has(fn["sub_823C2BC0"], LisHi("r4", AttribHash("ChallengeSeriesRace"))) &&
                  Has(fn["sub_823C2BC0"], Ori("r4", AttribHash("ChallengeSeriesRace"))),
            "the Challenge Series getter: flag 0x8000, else ChallengeSeriesRace");
        Check(Has(fn["sub_821F3718"], "bl 0x823c2bc0"), "key 3016 is the Challenge Series getter");
        Check(Has(fn["sub_821F4318"], "lwz r11,19856(r11)") && Has(fn["sub_821F4318"], "lwz r11,27532(r11)"),
            "key 3042 is \"no race\" (the race status' race)");
        const auto& career = fn["sub_82408E18"];
        Check(Has(career, "lis r11,-32058") && Has(career, "lwz r11,19856(r11)") &&
                  Then(career, "lwz r11," + std::to_string(kRaceContext) + "(r11)", "cmpwi cr6,r11," + std::to_string(kCareerContext), 1),
            "IsCareerMode: the race status' context +27528 == 3");
        Check(setCops == 1 && setCopsIn.rfind("sub_82591E80", 0) == 0,
            "SetCopsInRace is called once, by the Quick Race build (sub_82591E80): " + std::to_string(setCops) + " in " + setCopsIn);
        Check(Then(fn["sub_82591E80"], "lbz r4,12(r30)", "bl 0x823c78c8", 1), "with the Cops row's byte (+0xC)");
    }

    void Hooks(const std::filesystem::path& hookFile)
    {
        const std::string text = Read(hookFile);
        for (const char* f : { "sub_8253A258", "sub_824310C8", "sub_82431160", "sub_82326668", "sub_82326890" })
            Check(text.find(std::string("\nPPC_FUNC(") + f + ")\n{") != std::string::npos, std::string("the hook file overrides ") + f);
        Check(text.find("bust::ArrestNis(") != std::string::npos && text.find("bust::QuickRaceWithCops(") != std::string::npos &&
                  text.find("bust::KeepMenu(") != std::string::npos,
            "the hooks use the header's rules");
        Check(text.find("sub_823C2A10") != std::string::npos && text.find("sub_823C2BC0") != std::string::npos,
            "the hooks ask the race with the game's getters");
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "usage: %s <ppc-carbon dir> <game/carbon/quick_race_bust.cpp>\n", argv[0]);
        return 2;
    }
    Rules();
    if (!std::filesystem::is_directory(argv[1]))
        fprintf(stderr, "SKIP: no %s (the generated code checks need the recompiled game)\n", argv[1]);
    else
        Generated(argv[1]);
    Hooks(argv[2]);
    if (s_failed)
    {
        fprintf(stderr, "%d check(s) failed\n", s_failed);
        return 1;
    }
    printf("carbon_quick_race_bust_test: all checks passed\n");
    return 0;
}
