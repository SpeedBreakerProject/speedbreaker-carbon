// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon's mini-map: its road tiles meet at their joins
// (game/carbon/mini_map.h: the fault and the rule).
//
// One function override (the generated functions are weak; no ppc-carbon/
// regeneration): sub_82359FC8, the mini-map's update (r3 = the mini-map).
// After it, each tile that shows gets the corners that the drawing's half
// texel turns into the whole texture, for the size its texture has
// (sub_822CC0E0, the game's own look-up by the texture's name, as the
// drawing's). The game doesn't write them again, so this happens once per
// HUD.
// NFSMW_MINI_MAP=0 leaves them as the game has them (an A/B switch).
// NFSMW_MINI_MAP_LOG=1: once a second (stderr), how many updates ran and how
// many tiles they widened (four as a race's HUD appears, then none).
#include <stdafx.h>
#include <region/region.h>
#include <game/carbon/mini_map.h>

#include <kernel/function.h>

#include <bit>
#include <chrono>
#include <cstdlib>
#include <mutex>

extern "C" PPC_FUNC(__imp__sub_82359FC8);
extern "C" PPC_FUNC(__imp__sub_822CC0E0);

namespace
{
    using namespace game::carbon_mini_map;

    const bool s_enabled = [] {
        const char* v = std::getenv("NFSMW_MINI_MAP");
        const bool on = !(v && v[0] == '0');
        if (!on)
            fprintf(stderr, "[minimap] NFSMW_MINI_MAP=0: the mini-map's tiles as the game draws them (a texel missing at each join)\n");
        return on;
    }();
    const bool s_log = [] {
        const char* v = std::getenv("NFSMW_MINI_MAP_LOG");
        return v && v[0] && v[0] != '0';
    }();

    Corners Load(uint8_t* base, uint32_t at)
    {
        auto f = [&](uint32_t offset) { return std::bit_cast<float>(uint32_t(PPC_LOAD_U32(at + offset))); };
        return { f(0), f(4), f(8), f(12) };
    }

    void Store(uint8_t* base, uint32_t at, const Corners& c)
    {
        PPC_STORE_U32(at + 0, std::bit_cast<uint32_t>(c.u0));
        PPC_STORE_U32(at + 4, std::bit_cast<uint32_t>(c.v0));
        PPC_STORE_U32(at + 8, std::bit_cast<uint32_t>(c.u1));
        PPC_STORE_U32(at + 12, std::bit_cast<uint32_t>(c.v1));
    }

    // The game's record of the texture with this name hash (r3; r4 = 0: none
    // if it isn't loaded), on a copy of the hook's context with its stack
    // below the caller's.
    uint32_t Texture(const PPCContext& ctx, uint8_t* base, uint32_t hash)
    {
        PPCContext c = ctx;
        c.r1.u64 = ctx.r1.u32 - 0x100;
        c.r3.u64 = hash;
        c.r4.u64 = 0;
        c.r5.u64 = 0;
        SB_ORIGINAL(sub_822CC0E0)(c, base);
        return c.r3.u32;
    }
}

SB_HOOK(sub_82359FC8)
{
    const uint32_t miniMap = ctx.r3.u32;
    SB_ORIGINAL(sub_82359FC8)(ctx, base);
    if (!s_enabled && !s_log)
        return;
    uint32_t widened = 0;
    Corners first{};
    for (uint32_t i = 0; i < kTileCount; i++)
    {
        const uint32_t object = PPC_LOAD_U32(miniMap + kTiles + 4 * i);
        const uint32_t data = object ? PPC_LOAD_U32(object + kObjectData) : 0;
        if (!data)
            continue;
        const Corners c = Load(base, data + kCorners);
        if (s_enabled && Ours(c) && !(PPC_LOAD_U32(object + kFlags) & kHidden))
        {
            const uint32_t texture = Texture(ctx, base, PPC_LOAD_U32(object + kTexture));
            const int width = texture ? int16_t(PPC_LOAD_U16(texture + kWidth)) : 0;
            const int height = texture ? int16_t(PPC_LOAD_U16(texture + kHeight)) : 0;
            if (width > 1 && height > 1 && !(c == Widened(width, height)))
            {
                Store(base, data + kCorners, Widened(width, height));
                widened++;
                static std::once_flag once;
                std::call_once(once, [&] {
                    fprintf(stderr, "[minimap] the mini-map's tiles meet: their %dx%d texture (%g %g %g %g) widened by the half texel the game "
                                    "trims (NFSMW_MINI_MAP=0: as the game draws them)\n", width, height, c.u0, c.v0, c.u1, c.v1);
                });
            }
        }
        if (i == 0)
            first = Load(base, data + kCorners);
    }
    if (s_log)
    {
        // The game's main thread alone runs the update.
        static uint32_t updates = 0, tiles = 0;
        static auto since = std::chrono::steady_clock::now();
        updates++;
        tiles += widened;
        if (const auto now = std::chrono::steady_clock::now(); now - since >= std::chrono::seconds(1))
        {
            fprintf(stderr, "[minimap] %u updates, %u tiles widened; the first tile %.6f %.6f %.6f %.6f\n", updates, tiles, first.u0, first.v0, first.u1, first.v1);
            updates = tiles = 0;
            since = now;
        }
    }
}
