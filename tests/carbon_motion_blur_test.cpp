// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_motion_blur_test <ppc-carbon dir> <game/carbon/motion_blur.cpp>:
// Settings > Graphics > Motion Blur in NFS: Carbon (GitHub speedbreaker-carbon
// #9). The hook gives the answer the game's own blur set-up (sub_82506AA0)
// gives when it doesn't blur; the generated code must still be the one it was
// written for (a different XEX or recompiler config must fail here, not in a
// game):
//   1. the set-up keeps the four floats' address (r5), and its answer for "no
//      blur" is r3 = 0, four zeros and the flag byte cleared;
//   2. the blur (sub_825070F0) asks it first, and an r3 of 0 leaves the
//      function with nothing drawn; nobody else calls the set-up;
//   3. the flag byte is read by the set-up and by the scene's (sub_824E94E8:
//      mode 2 with the blur, 3 without) only;
//   4. the hook runs the original, asks the setting, and gives that answer.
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

    size_t Count(const std::string& text, const std::string& needle)
    {
        size_t n = 0;
        for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
            n++;
        return n;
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
    if (argc < 3)
    {
        fprintf(stderr, "usage: carbon_motion_blur_test <ppc-carbon dir> <motion_blur.cpp>\n");
        return 2;
    }

    std::map<std::string, Lines> code;
    size_t setUpCalls = 0, flagReads = 0, flagWrites = 0;
    const std::set<std::string> wanted = { "sub_82506AA0", "sub_825070F0", "sub_824E94E8" };
    for (const auto& entry : std::filesystem::directory_iterator(argv[1]))
    {
        const std::string file = entry.path().filename().string();
        if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
            continue;
        const std::string text = Read(entry.path());
        setUpCalls += Count(text, "\tsub_82506AA0(ctx, base);");
        for (size_t at = text.find(",21247("); at != std::string::npos; at = text.find(",21247(", at + 1))  // 0x82C652FF: lis -32058, 21247
        {
            const size_t line = text.rfind('\n', at) + 1;
            flagReads += text.compare(line, 8, "\t// lbz ") == 0;
            flagWrites += text.compare(line, 8, "\t// stb ") == 0;
        }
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

    // 1. The set-up.
    const Lines& setUp = code["sub_82506AA0"];
    Check(Find(setUp, { "mr r31,r5", "mr r30,r3" }) != std::string::npos, "the set-up's four floats go to r5's address");
    Check(Find(setUp, { "li r3,0", "cmpwi cr6,r28,1", "stw r3,0(r31)", "stw r3,4(r31)", "stw r3,8(r31)", "stw r3,12(r31)" }) != std::string::npos,
        "the set-up's own answer without the blur: r3 = 0 and four zeros");
    Check(Find(setUp, { "li r3,1", "stb r3,21247(r10)" }) != std::string::npos, "the set-up's flag with the blur");
    Check(Find(setUp, { "li r3,0", "stb r3,21247(r10)" }) != std::string::npos, "the set-up's flag without it");
    Check(Find(setUp, { "lis r10,-32058" }) != std::string::npos, "the flag's page: 0x82C60000");
    // 2. The blur.
    const Lines& blur = code["sub_825070F0"];
    const size_t ask = Find(blur, { "bl 0x82506aa0", "clrlwi r11,r3,24", "cmplwi cr6,r11,0", "beq cr6,0x825075d0" });
    Check(ask != std::string::npos && ask < 12, "the blur asks the set-up first and leaves on 0");
    size_t callsBefore = 0;
    for (size_t i = 0; i < ask && i < blur.size(); i++)
        callsBefore += blur[i].rfind("bl 0x82", 0) == 0 && blur[i] != "bl 0x8279bfb8";  // (the register save)
    Check(callsBefore == 0, "nothing is drawn before it asks");
    Check(setUpCalls == 1, "the set-up has one caller (" + std::to_string(setUpCalls) + ")");
    // 3. The flag.
    const Lines& scene = code["sub_824E94E8"];
    Check(Find(scene, { "lbz r10,21247(r10)", "cmplwi cr6,r10,0" }) != std::string::npos, "the scene's set-up reads the flag");
    const size_t with = Find(scene, { "li r4,2" }), without = Find(scene, { "li r4,3" });
    Check(with != std::string::npos && without != std::string::npos && with < without, "scene mode 2 with the blur, 3 without");
    Check(flagReads == 2 && flagWrites == 3, "the flag is read twice and written three times (" + std::to_string(flagReads) + ", " +
        std::to_string(flagWrites) + ")");

    // 4. The hook.
    const std::string hook = Without(Read(argv[2]));
    const size_t at = hook.find("PPC_FUNC(sub_82506AA0)");
    Check(at != std::string::npos, "the hook overrides the set-up");
    const std::string body = at == std::string::npos ? std::string() : hook.substr(at);
    const size_t keep = body.find("= ctx.r5.u32;"), original = body.find("__imp__sub_82506AA0(ctx, base);"),
        setting = body.find("settings::GetInt(settings::Id::MotionBlur) != settings::kMotionBlurOff"), leave = body.find("return;"),
        zero = body.find("PPC_STORE_U32(scale + 4 * i, 0);"), flag = body.find("PPC_STORE_U8(kBlurFlag, 0);"), answer = body.find("ctx.r3.u64 = 0;");
    Check(keep < original && original < setting && setting < leave && leave < zero && zero < flag && flag < answer && answer != std::string::npos,
        "the hook: r5 kept, the original, the setting, then the game's own answer without the blur");
    Check(hook.find("kBlurFlag = 0x82C652FF;") != std::string::npos && 0x82C652FFu == 0x82C60000u + 21247, "the hook's flag is the game's");

    if (s_failed)
        return fprintf(stderr, "%d failed\n", s_failed), 1;
    printf("carbon_motion_blur_test: ok\n");
    return 0;
}
