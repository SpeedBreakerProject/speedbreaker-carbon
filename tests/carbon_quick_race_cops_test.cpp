// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_quick_race_cops_test <ppc-carbon dir> <game/carbon/quick_race_cops.cpp>:
// NFS: Carbon's Quick Race Options > Cops (game/carbon/quick_race_cops.h).
//   1. The rules: the row is in the race types with Traffic Level, and Cops
//      stay Off in split screen and Tracking Mode; the hash names the
//      archive's files as the game's own (the row's list item is named by it).
//   2. The generated code still matches what the header names (a different
//      XEX or recompiler config must fail here, not in a game):
//      - the store's Get, Set and Change for key 5093 use the record's byte
//        +0xC (0x2B0A8 + 0xC), the defaults leave it 0 and the heat 1;
//      - the quick race passes that byte to GRaceCustom::SetCopsInRace,
//        which sets the race index's flag 0x800 and "CopsInRace", which
//        GetCopsInRace reads;
//      - the On/Off widget's constructor takes the title and the key and
//        shows "On"/"Off"; the factory makes it 0x84 bytes;
//      - the screen is 0x194 bytes, its 10 rows end there (so the Cops row
//        is kept outside them), and its rules read keys 5090 and 5097;
//      - each race type's setup (the dispatch in sub_826449E0) asks for
//        Traffic Level exactly in the race types HasCopsRow names, and the
//        hooked setups are those; Circuit's rows (made by its hook) are
//        kCircuitRows, all ten of the layout's slots.
//   3. The hook file overrides those functions.
// Build by hand: c++ -std=c++20 -O2 -I runtime tests/carbon_quick_race_cops_test.cpp -o /tmp/carbon_quick_race_cops_test
#include <game/carbon/quick_race_cops.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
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

    using namespace game::carbon_cops;

    void Rules()
    {
        for (uint32_t t = 0; t < 16; t++)
        {
            const bool city = t == 1 || t == 2 || t == 7 || t == 8 || t == 12;
            Check(HasCopsRow(t) == city, "race type " + std::to_string(t) + ": a Cops row only with Traffic Level");
        }
        Check(!KeepOff(0, 0), "Solo: the player chooses");
        Check(!KeepOff(2, 0), "Game Mode 2: the player chooses");
        Check(KeepOff(1, 0), "split screen: Off");
        Check(KeepOff(0, 1), "Tracking Mode: Off");
        Check(FeHash("LANGUAGES\\ENGLISH_GLOBAL.BIN") == 0xA2F278D3u, "the hash is the game's (NFS/ZDIR.BIN's key)");
        Check(FeHash("option_1") == FeHash("OPTION_1"), "the hash is on upper case");
        Check(kCopsKey / 1000 == 5 && kGameModeKey / 1000 == 5 && kTrackingKey / 1000 == 5, "one store: 5");
        Check(kStoreTable == 0x82B88788u + 8, "the stores follow the manager's vtable and one word");
    }

    // The asm comments of the named functions in the generated code, one
    // instruction per line ("lbz r4,12(r30)").
    std::map<std::string, std::vector<std::string>> LoadFunctions(const std::filesystem::path& ppc, const std::set<std::string>& names,
        std::map<std::string, std::string>& bodies)
    {
        std::map<std::string, std::vector<std::string>> found;
        for (const auto& entry : std::filesystem::directory_iterator(ppc))
        {
            const std::string file = entry.path().filename().string();
            if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
                continue;
            const std::string text = Read(entry.path());
            for (const std::string& name : names)
            {
                const std::string head = "PPC_FUNC_IMPL(__imp__" + name + ") {";
                const size_t at = text.find(head);
                if (at == std::string::npos)
                    continue;
                const size_t end = text.find("\n}\n", at);
                const std::string body = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
                bodies[name] = body;
                std::vector<std::string> asmLines;
                std::istringstream lines(body);
                std::string line;
                while (std::getline(lines, line))
                {
                    const size_t c = line.find("// ");
                    if (c != std::string::npos && line.find_first_not_of('\t') == c)
                        asmLines.push_back(line.substr(c + 3));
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

    // The value lis/ori make, as the generated comments write them.
    std::string Lis(const std::string& r, uint32_t v)
    {
        return "lis " + r + "," + std::to_string(int16_t(v >> 16));
    }
    std::string Ori(const std::string& r, uint32_t v)
    {
        return "ori " + r + "," + r + "," + std::to_string(v & 0xFFFF);
    }

    void Generated(const std::filesystem::path& ppc)
    {
        const std::vector<std::string> setups = { "sub_82644B90", "sub_82644C98", "sub_82644D70", "sub_82644E90", "sub_82644F70",
            "sub_82644FF8", "sub_82645070", "sub_82645120", "sub_826451A0", "sub_82645280" };
        std::set<std::string> names = { "sub_821F8280", "sub_821F8EC0", "sub_821F9BB8", "sub_821D3860", "sub_82591E80",
            "sub_823C78C8", "sub_823C2A10", "sub_826438E8", "sub_82645330", "sub_82309CE0", "sub_82643D60", "sub_82643EC0",
            "sub_826449E0", "sub_82316B90", "sub_82317DB0", "sub_82313658" };
        names.insert(setups.begin(), setups.end());
        std::map<std::string, std::string> bodies;
        auto fn = LoadFunctions(ppc, names, bodies);
        bool all = true;
        for (const std::string& n : names)
        {
            Check(fn.count(n) == 1, n + " is in the generated code");
            all = all && fn.count(n) == 1;
        }
        if (!all)
            return;

        // The record's cops byte: 0x2B0A8 + 0xC = 0x2B0B4 (lis 2; ori 0xB0B4).
        Check(Has(fn["sub_821F8280"], "ori r9,r10,45236"), "Get reads the record's byte +0xC");
        Check(Has(fn["sub_821F8EC0"], "ori r9,r9,45236"), "Set writes the record's byte +0xC");
        Check(Then(fn["sub_821F9BB8"], "lbz r10,12(r11)", "cntlzw r10,r10") && Has(fn["sub_821F9BB8"], "stb r10,12(r11)"),
            "Change flips the record's byte +0xC");
        Check(Has(fn["sub_821F8280"], "addi r11,r28,-5023") && Has(fn["sub_821F8280"], "cmplwi cr6,r11,75"),
            "Get's keys are 5023..5098: 5093 among them");
        Check(Then(fn["sub_821D3860"], "li r11,0", "stb r11,12(r3)", 8) && Has(fn["sub_821D3860"], "stb r10,9(r3)") &&
                  Has(fn["sub_821D3860"], "li r10,1"),
            "the defaults: cops 0, heat 1");

        Check(Then(fn["sub_82591E80"], "lbz r4,12(r30)", "bl 0x823c78c8"), "the quick race passes the cops byte to SetCopsInRace");
        Check(Then(fn["sub_82591E80"], "lbz r11,9(r30)", "stw r11,32(r31)"), "with cops on, the heat becomes the race's (+0x20)");
        Check(Has(fn["sub_823C78C8"], "ori r10,r10,2048") && Has(fn["sub_823C78C8"], Lis("r4", 0x3918E889)) &&
                  Has(fn["sub_823C78C8"], Ori("r4", 0x3918E889)),
            "SetCopsInRace: the index's flag 0x800 and the CopsInRace attribute");
        Check(Has(fn["sub_823C2A10"], "rlwinm r3,r11,21,31,31") && Has(fn["sub_823C2A10"], Ori("r4", 0x3918E889)),
            "GetCopsInRace reads flag 0x800, else the attribute");

        const auto& ctor = fn["sub_826438E8"];
        Check(Has(ctor, "lwz r10,0(r4)") && Has(ctor, "stw r10,12(r3)"), "the widget's title is *r4");
        Check(Has(ctor, "stw r5,104(r3)") && Has(ctor, "stw r5,116(r3)"), "the widget's key is r5");
        Check(Has(ctor, Ori("r7", 0x417B2604)) && Has(ctor, Ori("r10", 0x70DFE5C2)), "the widget shows On and Off");
        Check(Then(fn["sub_82645330"], "li r3," + std::to_string(kToggleSize), "bl 0x821a3320", 1),
            "the factory allocates the On/Off widget's 0x84 bytes");
        Check(Has(fn["sub_82645330"], "li r3," + std::to_string(kListItemSize)), "the factory allocates 0x50-byte list items");
        Check(Has(fn["sub_82316B90"], "stb r4,100(r3)") && Has(fn["sub_82317DB0"], "stb r11,100(r3)"),
            "SetEnabled and Disable: the widget's +0x64");

        Check(Has(fn["sub_82309CE0"], "li r3,404"), "the screen is 0x194 bytes");
        Check(Has(fn["sub_82643D60"], "addi r10,r31,364") && Has(fn["sub_82643D60"], "li r9,10"),
            "its 10 rows at +0x16C end at 0x194: the Cops row is kept outside them");
        Check(Has(fn["sub_82643EC0"], "li r4," + std::to_string(kGameModeKey)) &&
                  Has(fn["sub_82643EC0"], "li r4," + std::to_string(kTrackingKey)),
            "the screen's rules read Game Mode and Tracking Mode");

        // The dispatch: race type t is case t - 1; its setup asks for
        // Traffic Level (factory type 4: li r6,4) or not.
        const std::string& disp = bodies["sub_826449E0"];
        std::set<std::string> traffic;
        for (const std::string& s : setups)
            if (Then(fn[s], "li r6,4", "bl 0x82645330", 6))
                traffic.insert(s);
        Check(traffic == std::set<std::string>{ "sub_82644B90", "sub_82644D70", "sub_82645280" },
            "the setups with Traffic Level are the three hooked");
        std::regex caseRe(R"(case (\d+):\s*goto (loc_[0-9A-F]+);)");
        int cases = 0;
        for (auto it = std::sregex_iterator(disp.begin(), disp.end(), caseRe); it != std::sregex_iterator(); ++it)
        {
            cases++;
            const uint32_t raceType = uint32_t(std::stoi((*it)[1])) + 1;
            const std::string label = (*it)[2].str() + ":";
            const size_t at = disp.find("\n" + label);
            std::string setup;
            if (at != std::string::npos)
            {
                std::smatch m;
                const std::string after = disp.substr(at, 200);
                if (std::regex_search(after, m, std::regex(R"(// bl 0x([0-9a-f]{8}))")))
                {
                    std::string hex = m[1].str();
                    for (char& ch : hex)
                        ch = char(toupper(ch));
                    setup = "sub_" + hex;
                }
            }
            Check(HasCopsRow(raceType) == (traffic.count(setup) == 1),
                "race type " + std::to_string(raceType) + " (" + (setup.empty() ? "no setup" : setup) + "): HasCopsRow matches its Traffic Level");
        }
        Check(cases == 14, "the dispatch has race types 1..14");

        // Circuit's rows, which its hook makes itself: the factory's slot and
        // type for each, in order (li r4 slot ... li r6 type ... bl factory).
        std::vector<uint32_t> circuit;
        int slot = -1, type = -1;
        bool slotsMatch = true;
        for (const std::string& l : fn["sub_82644D70"])
        {
            if (l.rfind("li r4,", 0) == 0)
                slot = std::stoi(l.substr(6));
            if (l.rfind("li r6,", 0) == 0)
                type = std::stoi(l.substr(6));
            if (l == "bl 0x82645330")
            {
                circuit.push_back(uint32_t(type));
                slotsMatch = slotsMatch && slot == type;
            }
        }
        Check(circuit == std::vector<uint32_t>(std::begin(kCircuitRows), std::end(kCircuitRows)),
            "Circuit's setup asks for the rows the hook makes, in that order");
        Check(slotsMatch, "Circuit's rows' slots are their types");
        Check(circuit.size() == kRowSlots, "Circuit fills the layout's ten slots: Cops takes Tracking Mode's");
        // The list binds its n-th row to OPTION_n and deletes one without.
        Check(Has(fn["sub_82313658"], "bl 0x823107f0"), "the screen adds rows through the list");
    }

    void Hooks(const std::filesystem::path& hookFile)
    {
        const std::string text = Read(hookFile);
        for (const char* f : { "sub_82644D70", "sub_82644B90", "sub_82645280", "sub_82643EC0", "sub_826449E0", "sub_82643E58" })
            Check(text.find(std::string("\nPPC_FUNC(") + f + ")\n{") != std::string::npos, std::string("the hook file overrides ") + f);
        Check(text.find("cops::kCopsKey") != std::string::npos, "the row is on the cops key");
        Check(text.find("cops::KeepOff(") != std::string::npos && text.find("cops::HasCopsRow(") != std::string::npos,
            "the hooks use the header's rules");
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "usage: %s <ppc-carbon dir> <game/carbon/quick_race_cops.cpp>\n", argv[0]);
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
    printf("carbon_quick_race_cops_test: all checks passed\n");
    return 0;
}
