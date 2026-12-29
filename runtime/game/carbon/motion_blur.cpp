// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// Settings > Graphics > Motion Blur for NFS: Carbon: Original or Off (Most
// Wanted's switch, gpu/renderer.cpp's ShaderOverride, on Carbon's code).
//
// Carbon's speed blur is passes of its own (sub_825070F0: a half-size copy of
// the picture, three times "motionblur", then "composite_blur"), not a term of
// the full-screen combine, so there is no shader to replace. Its set-up
// (sub_82506AA0; r4 = the view, r5 = where its four floats go) answers in r3
// whether to blur, and keeps the byte kBlurFlag, by which sub_824E94E8 sets up
// the next frame's scene. The game has a path without the blur: every drive
// under 10 m/s, and every scene for which it clears its own switch
// (0x82B759B3), gets r3 = 0, four zeros and the flag cleared, and none of the
// passes is drawn. Off gives that answer for every frame.
//
// The game's own switch stays as the game writes it (its other threads may),
// so Original is the game's own behaviour at once when the row changes.
#include <stdafx.h>

#include <kernel/function.h>
#include <kernel/memory.h>
#include <user/settings.h>

extern "C" PPC_FUNC(__imp__sub_82506AA0);

namespace
{
    constexpr uint32_t kBlurFlag = 0x82C652FF;  // "this view's frame is blurred"
}

// The speed blur's set-up (view state, view, its four floats).
PPC_FUNC(sub_82506AA0)
{
    const uint32_t scale = ctx.r5.u32;
    __imp__sub_82506AA0(ctx, base);
    if (settings::GetInt(settings::Id::MotionBlur) != settings::kMotionBlurOff)
        return;
    for (uint32_t i = 0; i < 4; i++)
        PPC_STORE_U32(scale + 4 * i, 0);
    PPC_STORE_U8(kBlurFlag, 0);
    ctx.r3.u64 = 0;
}
