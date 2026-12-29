// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_mini_map_test <ppc-carbon dir> <game/carbon/mini_map.cpp>:
// NFS: Carbon's mini-map, whose road tiles are widened by the half texel the
// game trims (game/carbon/mini_map.h's rule, game/carbon/mini_map.cpp's hook).
//   1. The rule, on tiles of any size: the trim ends on the whole texture;
//      corners written once by the menu's file are widened by the first
//      update and left alone by the later ones; a new HUD's again.
//   2. The generated code still does what the hook relies on (a different XEX
//      or recompiler config must fail here, not in a game): the update takes
//      its four tiles from +52..64, sets their texture and whether they show,
//      and writes through an object's data only the round mask's corners and
//      the parent's place, never a tile's own corners; the drawing moves those
//      by a constant over the texture's width and height, inward; the game's
//      own code reads a picture's size and corners as the hook does.
//   3. The hook: the game's update first, then all four tiles, only those that
//      show and only corners of ours, by their texture's size, and the switch.
// Build by hand: c++ -std=c++20 -O2 -I runtime tests/carbon_mini_map_test.cpp -o /tmp/carbon_mini_map_test
#include <game/carbon/mini_map.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <utility>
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

    using namespace game::carbon_mini_map;

    constexpr Corners kWhole{ 0.0f, 0.0f, 1.0f, 1.0f };

    // One update's part of the hook on one tile; whether it wrote.
    bool Update(Corners& tile, int width, int height)
    {
        if (!Ours(tile) || tile == Widened(width, height))
            return false;
        tile = Widened(width, height);
        return true;
    }

    // sub_824F0418 on a texture of this size.
    Corners Trimmed(const Corners& c, int width, int height)
    {
        const float u = 0.5f / float(width), v = 0.5f / float(height);
        return { c.u0 + u, c.v0 + v, c.u1 - u, c.v1 - v };
    }

    void Rule()
    {
        for (const auto& [w, h] : { std::pair{ 128, 128 }, { 256, 256 }, { 512, 512 }, { 256, 128 }, { 64, 64 } })
        {
            const std::string size = std::to_string(w) + "x" + std::to_string(h);
            Corners tile = kWhole;
            Check(Update(tile, w, h), size + ": the first update widens a tile");
            Check(Trimmed(tile, w, h) == kWhole, size + ": the trim ends on the whole texture");
            const Corners once = tile;
            int again = 0;
            for (int i = 0; i < 100000; i++)
                again += Update(tile, w, h);
            Check(again == 0 && tile == once, size + ": later updates leave it: nothing adds up");
            tile = kWhole;  // a new race's HUD
            Check(Update(tile, w, h) && tile == once, size + ": a new HUD's tile is widened again");
        }
        // The other size's half texel isn't right: half of the fault stays, or
        // the roads jump the other way.
        Check(!(Trimmed(Widened(128, 128), 256, 256) == kWhole) && !(Trimmed(Widened(256, 256), 128, 128) == kWhole), "told apart: another size's half texel");
        Corners tile = kWhole;
        Update(tile, 128, 128);
        Check(Update(tile, 256, 256) && tile == Widened(256, 256), "a tile whose texture's size changes gets the new one's corners, not both");
        for (const Corners& part : { Corners{ 0.0f, 0.0f, 0.5f, 1.0f }, { 0.25f, 0.25f, 0.75f, 0.75f }, { 0.0f, 0.0f, 1.0f, 0.5f }, { 0.0f, 0.0f, 0.0f, 0.0f } })
        {
            Corners c = part;
            Check(!Update(c, 256, 256) && c == part, "corners that aren't the whole texture's are left alone");
        }
    }

    // The PowerPC text of `name`, one instruction per line.
    std::vector<std::string> Function(const std::filesystem::path& ppc, const std::string& name)
    {
        std::vector<std::string> out;
        const std::string head = "(__imp__" + name + ") {";
        for (const auto& entry : std::filesystem::directory_iterator(ppc))
        {
            const std::string file = entry.path().filename().string();
            if (file.rfind("ppc_recomp.", 0) != 0 || entry.path().extension() != ".cpp")
                continue;
            const std::string text = Read(entry.path());
            const size_t at = text.find(head);
            if (at == std::string::npos)
                continue;
            std::istringstream lines(text.substr(at, text.find("\n}\n", at) - at));
            for (std::string line; std::getline(lines, line);)
                if (line.rfind("\t// ", 0) == 0)
                    out.push_back(line.substr(4, line.find_last_not_of(" \r") - 3));
            break;
        }
        return out;
    }

    bool Has(const std::vector<std::string>& f, const std::string& insn)
    {
        for (const std::string& l : f)
            if (l == insn)
                return true;
        return false;
    }

    // The offsets that `f` stores floats at through a register loaded from
    // an object's data ([object + 44]).
    std::set<int> StoredThroughData(const std::vector<std::string>& f)
    {
        std::set<std::string> data;
        std::set<int> offsets;
        for (const std::string& l : f)
        {
            char to[8] = {}, from[8] = {};
            int offset = 0;
            if (sscanf(l.c_str(), "lwz %7[r0-9],%d(%7[r0-9])", to, &offset, from) == 3)
            {
                if (offset == int(kObjectData))
                    data.insert(to);
                else
                    data.erase(to);
            }
            else if (sscanf(l.c_str(), "stfs %7[f0-9],%d(%7[r0-9])", to, &offset, from) == 3 && data.count(from))
                offsets.insert(offset);
        }
        return offsets;
    }

    void GeneratedCode(const std::filesystem::path& ppc)
    {
        const std::vector<std::string> update = Function(ppc, "sub_82359FC8");
        Check(update.size() > 200, "sub_82359FC8 found (" + std::to_string(update.size()) + " instructions)");
        Check(Has(update, "mr r31,r3") && Has(update, "addi r25,r31,52") && Has(update, "lwz r11,0(r25)"), "the first tile: this + 52");
        for (const int at : { 56, 60, 64 })
            Check(Has(update, "lwz r11," + std::to_string(at) + "(r31)"), "a tile: this + " + std::to_string(at));
        const std::set<int> stored = StoredThroughData(update);
        Check(stored == std::set<int>{ 16, 20, 24, 28, 32, 36, 84, 88, 108, 112 }, "it writes the mask's corners and the parent's place only");
        Check(Has(update, "bl 0x82358c88") && Has(update, "stw r3,36(r11)"), "a tile's texture: its name's hash at +36");
        Check(Has(update, "ori r26,r11,1") && Has(update, "or r10,r10,r26") && Has(update, "rlwinm r10,r10,0,0,30") && Has(update, "stw r10,28(r11)"),
            "a tile that doesn't show: bit 0 at +28");
        for (int at = int(kCorners); at < int(kCorners) + 16; at += 4)
            Check(!stored.count(at), "never a tile's own corners (+" + std::to_string(at) + ")");

        const std::vector<std::string> draw = Function(ppc, "sub_824F0418");
        Check(draw.size() > 200, "sub_824F0418 found (" + std::to_string(draw.size()) + " instructions)");
        Check(Has(draw, "lhz r10,40(r5)") && Has(draw, "lhz r11,42(r5)"), "the texture's width and height");
        auto moved = [&](const char* how, const char* store) {
            for (size_t i = 0; i + 1 < draw.size(); i++)
                if (draw[i] == how && draw[i + 1] == store)
                    return true;
            return false;
        };
        Check(moved("fadds f13,f7,f13", "stfs f13,16(r3)") && moved("fadds f13,f13,f12", "stfs f13,20(r3)"), "the upper left corner moves inward");
        Check(moved("fsubs f13,f11,f13", "stfs f13,48(r3)") && moved("fsubs f13,f8,f13", "stfs f13,84(r3)"), "the right and lower sides too");

        // A picture's first corner in texels: the game's own reading of what
        // the hook reads.
        const std::vector<std::string> size = Function(ppc, "sub_822F9468");
        Check(Has(size, "li r5,0") && Has(size, "lwz r3,36(r31)") && Has(size, "bl 0x822cc0e0"), "a picture's texture, by its name's hash");
        Check(Has(size, "lhz r11,40(r3)") && Has(size, "lhz r11,42(r3)"), "the texture's width at +40, its height at +42");
        Check(Has(size, "lwz r10,44(r31)") && Has(size, "lfs f0,68(r10)") && Has(size, "lfs f0,72(r10)"), "the corners: +68 and +72 of its data");
        const std::vector<std::string> look = Function(ppc, "sub_822CC0E0");
        Check(Has(look, "mr r25,r4") && Has(look, "cmpwi cr6,r25,0") && Has(look, "li r3,0"), "sub_822CC0E0, r4 = 0: none if the texture isn't loaded");
    }

    bool HookReads(const std::string& s)
    {
        // Each of these, in this order.
        size_t at = 0;
        for (const char* part : { "SB_HOOK(sub_82359FC8)", "SB_ORIGINAL(sub_82359FC8)(ctx, base);", "for (uint32_t i = 0; i < kTileCount; i++)",
                 "PPC_LOAD_U32(miniMap + kTiles + 4 * i)", "PPC_LOAD_U32(object + kObjectData)", "Load(base, data + kCorners)",
                 "if (s_enabled && Ours(c) && !(PPC_LOAD_U32(object + kFlags) & kHidden))", "Texture(ctx, base, PPC_LOAD_U32(object + kTexture))",
                 "int16_t(PPC_LOAD_U16(texture + kWidth))", "int16_t(PPC_LOAD_U16(texture + kHeight))",
                 "if (width > 1 && height > 1 && !(c == Widened(width, height)))", "Store(base, data + kCorners, Widened(width, height));" })
        {
            at = s.find(part, at);
            if (at == std::string::npos)
                return false;
        }
        const size_t hook = s.find("SB_HOOK(sub_82359FC8)");
        return s.find("Store(base, data", hook) == at && s.find("Store(base, data", at + 1) == std::string::npos &&
            s.find("SB_ORIGINAL(sub_822CC0E0)(c, base);") < hook && s.find("c.r4.u64 = 0;") < hook;
    }

    void Hook(const std::string& path)
    {
        const std::string s = Read(path);
        Check(HookReads(s), path + ": the update, then the tiles");
        auto without = [&](const std::string& a, const std::string& b) {
            std::string t = s;
            const size_t i = t.rfind(a);
            Check(i != std::string::npos, path + " has \"" + a + "\"");
            return i == std::string::npos ? t : t.replace(i, a.size(), b);
        };
        Check(!HookReads(without("    SB_ORIGINAL(sub_82359FC8)(ctx, base);\n", "")), "told apart: without the game's update");
        Check(!HookReads(without("s_enabled && Ours(c)", "Ours(c)")), "told apart: without the switch");
        Check(!HookReads(without("s_enabled && Ours(c)", "s_enabled")), "told apart: any corners at all");
        Check(!HookReads(without(" && !(PPC_LOAD_U32(object + kFlags) & kHidden)", "")), "told apart: a tile that doesn't show");
        Check(!HookReads(without("data + kCorners, Widened(width, height));", "data + kCorners, Widened(128, 128));")), "told apart: one size for all");
        Check(!HookReads(without("i < kTileCount", "i < 1")), "told apart: one tile");
        Check(!HookReads(without("c.r4.u64 = 0;", "c.r4.u64 = 1;")), "told apart: a stand-in texture's size");
    }
}

int main(int argc, char** argv)
{
    if (argc != 3)
    {
        fprintf(stderr, "usage: %s <ppc-carbon dir> <game/carbon/mini_map.cpp>\n", argv[0]);
        return 2;
    }
    Rule();
    GeneratedCode(argv[1]);
    Hook(argv[2]);
    if (s_failed)
    {
        fprintf(stderr, "carbon_mini_map_test: %d checks FAILED\n", s_failed);
        return 1;
    }
    printf("carbon_mini_map_test: all checks passed\n");
    return 0;
}
