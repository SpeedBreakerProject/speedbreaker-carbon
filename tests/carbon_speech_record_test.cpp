// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_speech_record_test <ppc-carbon dir> <game/carbon/speech_record.cpp>:
// a spoken event NFS: Carbon has no record of (game/speech_record.h; Most
// Wanted's GitHub issue #46). The generated code must still be the one the
// hook was written for (a different XEX or recompiler config must fail here,
// not in a game):
//   1. the lookup answers 0 for an event that isn't listed, and a record is a
//      time, a count and who said it;
//   2. sub_82548FE8's first question reads the answer unchecked: the count,
//      and the time only for a count above 0, and nothing else; with the empty
//      record it goes where it goes for an event never said;
//   3. every other place that asks checks the answer first;
//   4. an event without attributes is dropped as soon as it is older than 0;
//   5. the rule, and the hook that goes by it.
// Build by hand: c++ -std=c++20 -O2 -I runtime tests/carbon_speech_record_test.cpp -o /tmp/carbon_speech_record_test
#include <game/speech_record.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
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

    // A generated function's instructions, one a line; a call is followed by
    // where it returns to ("returns 82549020"), which stands before it in C++.
    Lines Asm(const std::string& body)
    {
        Lines out;
        std::istringstream lines(body);
        std::string line;
        while (std::getline(lines, line))
        {
            while (!line.empty() && (line.back() == ' ' || line.back() == '\r'))
                line.pop_back();
            const size_t text = line.find_first_not_of('\t');
            if (text == std::string::npos)
                continue;
            if (line.compare(text, 3, "// ") == 0)
                out.push_back(line.substr(text + 3));
            else if (line.compare(text, 11, "ctx.lr = 0x") == 0)
                out.push_back("returns " + line.substr(text + 11, 8));
        }
        return out;
    }

    // Where `want` stands, one line right after the other; npos: nowhere.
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
    using namespace game::speech_record;
    if (argc < 3)
    {
        fprintf(stderr, "usage: carbon_speech_record_test <ppc-carbon dir> <speech_record.cpp>\n");
        return 2;
    }

    const std::string kLookup = "sub_82267980", kQuestion = "sub_82548FE8", kSaid = "sub_82267B50";
    std::map<std::string, Lines> code;  // the three functions, and everybody who calls the lookup
    for (const auto& entry : std::filesystem::directory_iterator(argv[1]))
    {
        const std::string file = entry.path().filename().string();
        if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
            continue;
        const std::string text = Read(entry.path());
        const std::string start = "PPC_FUNC_IMPL(__imp__", call = "\t" + kLookup + "(ctx, base);";
        auto take = [&](size_t at) {
            const size_t end = text.find("\n}\n", at);
            const std::string name = text.substr(at + start.size(), kLookup.size());
            if (!code.contains(name))
                code[name] = Asm(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
        };
        for (const std::string& name : { kLookup, kQuestion, kSaid })
            if (const size_t at = text.find(start + name + ")"); at != std::string::npos)
                take(at);
        for (size_t at = text.find(call); at != std::string::npos; at = text.find(call, at + 1))
            take(text.rfind(start, at));
    }
    for (const std::string& name : { kLookup, kQuestion, kSaid })
        Check(!code[name].empty(), name + " is in the generated code");
    auto has = [](const Lines& in, const Lines& want) { return Find(in, want) != std::string::npos; };

    // 1. The lookup and the record.
    const Lines& lookup = code[kLookup];
    Check(has(lookup, { "cmplw cr6,r3,r11", "beq cr6,0x822679e8", "lwz r11,0(r3)", "addi r3,r3,4", "cmpw cr6,r11,r29", "beq cr6,0x822679ec", "li r3,0" }),
        "the lookup answers 0 for an event that isn't listed");
    Check(has(code[kSaid], { "stw r10,0(r3)", "lhz r10,4(r3)", "addi r10,r10,1", "sth r10,4(r3)" }) && has(code[kSaid], { "or r11,r10,r11", "sth r11,6(r3)" }),
        "said: the record's time, its count and who said it");
    static_assert(kTime == 0 && kCount == 4 && kBy == 6 && kRecordBytes == 8);

    // 2. The unchecked question. (The list of the records, 0x82B91FA8, is
    // lis -32071, 8104; r23 is the event in the queue, r29 its record.)
    static_assert(0x82B91FA8 == (uint32_t(-32071) << 16) + 8104);
    const Lines& question = code[kQuestion];
    const Lines ask = { "lis r11,-32071", "lwz r4,8(r23)", "addi r27,r11,8104", "mr r3,r27", "bl 0x82267980", "returns 82549020", "lis r11,-32071", "mr r29,r3" };
    const size_t asked = Find(question, ask);
    Check(asked != std::string::npos, "82548FE8 looks the event's record up into r29, unchecked");
    const size_t reused = Find(question, { "mr r29,r3" }, asked == std::string::npos ? 0 : asked + ask.size());
    Check(has(question, { "lhz r11,4(r29)", "cmplwi cr6,r11,0", "beq cr6,0x8254921c", "rlwinm r11,r21,0,28,28", "cmplwi cr6,r11,0", "beq cr6,0x8254921c", "lwz r11,0(r29)" }),
        "it reads the count (Most Wanted's #46) and skips the time for a count of 0");
    if (asked != std::string::npos && reused != std::string::npos)
    {
        Lines uses;
        for (size_t i = asked + ask.size(); i < reused; i++)
            if (question[i].find("r29") != std::string::npos)
                uses.push_back(question[i]);
        Check(uses == Lines{ "lhz r11,4(r29)", "lwz r11,0(r29)" }, "and nothing else of it, before r29 is something else");
    }
    else
        Check(false, "r29 is something else later on");

    // 3. Everybody else.
    size_t asks = 0;
    for (const auto& [name, lines] : code)
        for (size_t i = 0; i + 1 < lines.size(); i++)
        {
            if (lines[i] != "bl 0x82267980")
                continue;
            asks++;
            const std::string where = lines[i + 1];
            size_t checked = i + 2;  // at most one other line comes first
            if (checked < lines.size() && lines[checked] != "cmplwi cr6,r3,0")
                checked++;
            const bool checks = checked < lines.size() && lines[checked] == "cmplwi cr6,r3,0";
            Check(checks == (where != "returns 82549020"), name + ", " + where + ": " + (checks ? "checks" : "doesn't check") + " the answer");
        }
    Check(asks == 24, "24 places look a record up (" + std::to_string(asks) + ")");

    // 4. The longest age (the attributes' +36; all zero without any).
    Check(has(question, { "lwz r11,16(r23)", "lfs f0,36(r30)", "lwz r31,-20676(r26)", "subf r11,r11,r31" }) &&
            has(question, { "fcmpu cr6,f13,f0", "ble cr6,0x82549138", "clrlwi r11,r21,31", "cmplwi cr6,r11,0", "beq cr6,0x82549138" }),
        "an event older than its longest age is dropped before that");

    // 5. The rule and the hook.
    constexpr uint32_t kHere = 0x82549020;
    Check(NeedsRecord(0, 0x82549020, kHere), "nothing found, and nobody checks");
    Check(!NeedsRecord(0, 0x82549164, kHere) && !NeedsRecord(0, 0x82267A08, kHere), "nothing found, and it's checked");
    Check(!NeedsRecord(0x40001000, 0x82549020, kHere), "a record");
    const std::string hook = Without(Read(argv[2]));
    for (const char* want : {
             "PPC_FUNC(sub_82267980)\n{\n    const uint32_t event = ctx.r4.u32, returnsTo = static_cast<uint32_t>(ctx.lr);\n    __imp__sub_82267980(ctx, base);\n",
             "    constexpr uint32_t kCarbonUnchecked = 0x82549020;",
             "    if (ctx.r3.u32 && !s_testNone)\n        return;\n",
             "    if (!NeedsRecord(s_testNone ? 0 : ctx.r3.u32, returnsTo, kCarbonUnchecked))\n        return;\n",
             "    ctx.r3.u64 = s_guard ? NeverSaid() : 0;\n}\n",
             "            void* p = g_userHeap.Alloc(kRecordBytes);\n            std::memset(p, 0, kRecordBytes);\n            return g_memory.MapVirtual(p);\n",
             "        const bool on = !(v && v[0] == '0');\n",
             "        return v && v[0] && v[0] != '0';\n",
         })
        Check(hook.find(want) != std::string::npos, std::string("the hook: ") + want);

    if (s_failed)
        return 1;
    printf("carbon_speech_record_test: ok (%zu places look a record up, one unchecked)\n", asks);
    return 0;
}
