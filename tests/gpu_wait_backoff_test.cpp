// The Direct3D GPU waits of both games (debug/d3d_waits.cpp, one back-off
// for both; game/carbon/d3d_waits.cpp): read, since both are hooks of the
// games' own functions.
//   1. The back-off: every poll counted, nothing when it's switched off
//      (NFSMW_GPU_WAIT_BACKOFF=0), the first 20 us spun, then a block until
//      the GPU writes what D3D polls (cpu/efficiency.h's kD3dSync) or a short
//      sleep (cpu/backoff.h); each game's own place of the counters in D3D's
//      device.
//   2. Each game's hook of D3D's hang check backs off before the game's own
//      check, with the check's arguments: Most Wanted's sub_825A5B20, NFS:
//      Carbon's sub_826E0088 (its lack of it spun a core).
//   3. A parked command processor (kCpSync) hears of every write pointer:
//      each game's ring update, after the game's own.
//   4. The generated code (ppc/, ppc-carbon/) still has what 1 to 3 rely on:
//      the hang check reads the device from its arguments and the counters'
//      address from there, and the ring update is the one that stores to the
//      command processor's register from a device.
// From the repo root:
//   clang++ -std=c++20 -O2 tests/gpu_wait_backoff_test.cpp -o build/gpu_wait_backoff_test
//   build/gpu_wait_backoff_test runtime/debug/d3d_waits.cpp runtime/game/carbon/d3d_waits.cpp
//     runtime/gpu/command_processor.cpp ppc ppc-carbon     ("-": that game's code isn't there)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { g_failures++; printf("  FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while (0)

namespace
{
    std::string Read(const std::filesystem::path& path)
    {
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

    // Without comments and white space.
    std::string Squash(const std::string& source)
    {
        std::string out;
        std::istringstream in(source);
        for (std::string line; std::getline(in, line);)
            for (char c : line.substr(0, line.find("//")))
                if (c != ' ' && c != '\t' && c != '\r')
                    out += c;
        return out;
    }

    // The body of the function that starts with `opening` (squashed); empty: none.
    std::string Body(const std::string& code, const std::string& opening)
    {
        const size_t at = code.find(opening + "{");
        if (at == std::string::npos)
            return {};
        size_t i = at + opening.size();
        int depth = 0;
        for (size_t p = i; p < code.size(); p++)
        {
            if (code[p] == '{')
                depth++;
            else if (code[p] == '}' && --depth == 0)
                return code.substr(i, p + 1 - i);
        }
        return {};
    }

    // Whether `parts` stand in `text` in this order.
    bool InOrder(const std::string& text, const std::vector<std::string>& parts, std::string& missing)
    {
        size_t at = 0;
        for (const std::string& part : parts)
        {
            at = text.find(part, at);
            if (at == std::string::npos)
            {
                missing = part;
                return false;
            }
            at += part.size();
        }
        return true;
    }

    void TestBackOff(const std::string& code)
    {
        printf("the back-off:\n");
        const std::string body = Body(code, "voidBackOff(uint32_targs,uint8_t*base)");
        CHECK(!body.empty(), "debug/d3d_waits.cpp has no BackOff");
        std::string missing;
        CHECK(InOrder(body, {
            "backoff::CountGpuWaitPoll();", "if(!backoff::Enabled(backoff::kGpuWait))return;",
            "if(now-lastPoll>std::chrono::microseconds(200))waitStart=now;", "lastPoll=now;",
            "if(now-waitStart<std::chrono::microseconds(20))return;",
            "if(efficiency::On(efficiency::kD3dSync)){", "d3dwaits::Watch(block);", "d3dwaits::Block()",
            "elsebackoff::GpuWaitPoll(std::chrono::microseconds(50));", "lastPoll=Clock::now();" }, missing),
            "not in its order: %s", missing.c_str());
        CHECK(body.find("device+kCounterBlock") != std::string::npos, "the counters' block isn't the game's");
        CHECK(code.find("#ifdefSB_GAME_CARBONconstexpruint32_tkCounterBlock=10768,kFenceIssued=10780;#else"
                        "constexpruint32_tkCounterBlock=10384,kFenceIssued=10396;#endif") != std::string::npos,
            "each game's place of the counters");
    }

    void TestHooks(const std::string& code, const std::string& carbon, const std::string& commandProcessor)
    {
        printf("the hooks:\n");
        std::string missing;
        // Most Wanted's, in its build only.
        const std::string mw = Body(code, "SB_HOOK(sub_825A5B20)");
        CHECK(InOrder(mw, { "guesttime::WaitWhileSuspended();", "BackOff(ctx.r3.u32,base);", "SB_ORIGINAL(sub_825A5B20)(ctx,base);" }, missing),
            "Most Wanted's hang check: %s", missing.c_str());
        CHECK(Body(code, "voidd3dwaits::Poll(uint32_targs,uint8_t*base)") == "{BackOff(args,base);}", "Poll isn't the back-off");
        const std::string cb = Body(carbon, "PPC_FUNC(sub_826E0088)");
        CHECK(InOrder(cb, { "guesttime::WaitWhileSuspended();", "d3dwaits::Poll(ctx.r3.u32,base);", "__imp__sub_826E0088(ctx,base);" }, missing),
            "Carbon's hang check: %s", missing.c_str());
        CHECK(carbon.find("backoff::") == std::string::npos, "Carbon's hook sleeps by itself");
        // The ring's write pointer: the game's store first, then the wake.
        CHECK(Body(commandProcessor, "SB_HOOK(sub_82596A20)") == "{SB_ORIGINAL(sub_82596A20)(ctx,base);gpu::WakeCommandProcessor();}",
            "Most Wanted's ring update");
        CHECK(Body(carbon, "PPC_FUNC(sub_826DB208)") == "{__imp__sub_826DB208(ctx,base);gpu::WakeCommandProcessor();}", "Carbon's ring update");
    }

    // The instructions of one recompiled function ("\t// lwz r31,0(r30)"), one a line.
    std::string Instructions(const std::filesystem::path& ppc, const std::string& function)
    {
        const std::string opening = "PPC_FUNC_IMPL(__imp__" + function + ")";
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(ppc, ec))
        {
            const std::string name = e.path().filename().string();
            if (!name.starts_with("ppc_recomp.") || !name.ends_with(".cpp"))
                continue;
            const std::string text = Read(e.path());
            const size_t at = text.find(opening);
            if (at == std::string::npos)
                continue;
            std::string out;
            std::istringstream in(text.substr(at, text.find("\n}\n", at) - at));
            for (std::string line; std::getline(in, line);)
                if (line.starts_with("\t// "))
                    out += line.substr(4) + "\n";
            return out;
        }
        return {};
    }

    struct Game
    {
        const char *name, *check, *update;
        const char *device, *counters;  // the hang check's loads of them
    };

    void TestCode(const char* dir, const Game& g)
    {
        if (std::string(dir) == "-" || !std::filesystem::exists(dir))
        {
            printf("%s's code: not here (%s), not checked\n", g.name, dir);
            return;
        }
        printf("%s's code:\n", g.name);
        std::string missing;
        const std::string check = Instructions(dir, g.check);
        CHECK(!check.empty(), "no %s in %s", g.check, dir);
        CHECK(InOrder(check, { g.device, g.counters }, missing), "%s: no \"%s\"", g.check, missing.c_str());
        const std::string update = Instructions(dir, g.update);
        CHECK(InOrder(update, { "lis r11,32712", "stw r29,1812(r11)" }, missing), "%s: no \"%s\"", g.update, missing.c_str());
    }
}

int main(int argc, char** argv)
{
    printf("gpu_wait_backoff_test\n");
    if (argc < 6)
    {
        printf("usage: gpu_wait_backoff_test <debug/d3d_waits.cpp> <game/carbon/d3d_waits.cpp> <gpu/command_processor.cpp> <ppc or -> "
               "<ppc-carbon or ->\n");
        return 2;
    }
    const std::string code = Squash(Read(argv[1])), carbon = Squash(Read(argv[2])), commandProcessor = Squash(Read(argv[3]));
    CHECK(!code.empty() && !carbon.empty() && !commandProcessor.empty(), "a file can't be read");
    TestBackOff(code);
    TestHooks(code, carbon, commandProcessor);
    TestCode(argv[4], { "Most Wanted", "sub_825A5B20", "sub_82596A20", "lwz r31,0(r30)", "lwz r11,10384(r31)" });
    TestCode(argv[5], { "NFS: Carbon", "sub_826E0088", "sub_826DB208", "lwz r29,0(r31)", "lwz r11,10768(r29)" });
    if (g_failures)
    {
        printf("%d FAILED\n", g_failures);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
