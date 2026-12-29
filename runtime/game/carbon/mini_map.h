// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon's mini-map: its road tiles meet at their joins, as Most
// Wanted's do (game/mini_map.h explains the fault; GitHub speedbreaker #145,
// found by TheDomTron). game/carbon/mini_map.cpp hooks the game,
// tests/carbon_mini_map_test.cpp checks this header and that file.
//
// Carbon's map is a grid of 16x16 tiles (<map>_CHOP0..255), cut edge to edge.
// Its drawing (sub_824F0418) moves each corner of a front end quad's texture
// inward by half a texel (0.5 / width, 0.5 / height), so a texel of map is
// missing at each join and a road that crosses it jumps.
//
// Two things differ from Most Wanted:
//   - The mini-map's update (sub_82359FC8, r3 = the mini-map) never writes
//     the tiles' corners: they keep what the menu's file gave them, the whole
//     texture. So they are widened once and stay so.
//   - The tiles are 256x256 texels, not 128x128: widened by half a texel of
//     128, the roads jumped as far the other way (seen at 2560x1440: a road's
//     edge stepped by +0.9 pixels as the game draws it, by -1.0 so, by
//     nothing with the right size). The hook asks the tile's texture for its
//     size, as the game's drawing does.
#pragma once
#include <game/mini_map.h>

namespace game::carbon_mini_map
{
    using mini_map::Corners;

    // The mini-map's four tiles (this = r3): pointers to their FEObjects.
    constexpr uint32_t kTiles = 52;
    constexpr uint32_t kTileCount = 4;
    // An FEObject: its flags (kHidden: not drawn), its texture's name hash,
    // its data, and in that a picture's texture corners.
    constexpr uint32_t kFlags = 28;
    constexpr uint32_t kHidden = 1;
    constexpr uint32_t kTexture = 36;
    constexpr uint32_t kObjectData = mini_map::kObjectData;
    constexpr uint32_t kCorners = mini_map::kCorners;
    // A texture's record: its width and height (16-bit).
    constexpr uint32_t kWidth = 40;
    constexpr uint32_t kHeight = 42;

    // The corners that the drawing's trim turns into the whole texture.
    constexpr Corners Widened(int width, int height)
    {
        const float u = 0.5f / float(width), v = 0.5f / float(height);
        return { 0.0f - u, 0.0f - v, 1.0f + u, 1.0f + v };
    }

    // The menu file's corners, or ones widened before (for another texture's
    // size): what may be written over. Any others are left alone.
    constexpr bool Ours(const Corners& c)
    {
        return c == Corners{ 0.0f, 0.0f, 1.0f, 1.0f } || (c.u0 < 0.0f && c.v0 < 0.0f && c.u1 > 1.0f && c.v1 > 1.0f);
    }
}
