// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon, busted in a Quick Race with cops (game/carbon/quick_race_bust.h):
// the pause menu the game opens after the arrest stays until Restart or Exit
// (or Photo, Options); B and Back no longer drop the busted player back into
// the race. Hooks, following that menu from the arrest to the screen:
//   - the end of an NIS (sub_8253A258): the arrest's, in a Quick Race with
//     cops, marks the EPause it makes (its constructor, sub_824310C8);
//   - that EPause firing (sub_82431160) marks the pause manager its
//     HandlePauseRequest makes (sub_82326668); any other pause manager
//     clears the mark (only one pause is ever open);
//   - the pause manager's B (sub_82326890): on the marked one's main menu,
//     nothing. Everything else is the game's.
#include <stdafx.h>
#include <game/carbon/quick_race_bust.h>

#include <atomic>

#include <kernel/function.h>
#include <kernel/memory.h>

extern "C" PPC_FUNC(__imp__sub_8253A258);  // the end of an NIS (the NIS manager)
extern "C" PPC_FUNC(__imp__sub_824310C8);  // EPause's constructor (it, player, force)
extern "C" PPC_FUNC(__imp__sub_82431160);  // EPause fires: FEManager::HandlePauseRequest
extern "C" PPC_FUNC(__imp__sub_82326668);  // a FEPauseStateManager (FEManager) -> it
extern "C" PPC_FUNC(__imp__sub_82326890);  // FEPauseStateManager: B
PPC_FUNC(sub_823C2A10);  // the race's GetCopsInRace
PPC_FUNC(sub_823C2BC0);  // the race's "ChallengeSeriesRace"

namespace
{
    namespace bust = game::carbon_bust;

    // Guest addresses; the game's main thread only.
    std::atomic<bool> s_arrestNis = false;     // inside the arrest's end, in a Quick Race with cops
    std::atomic<uint32_t> s_arrestPause = 0;   // the EPause it made
    std::atomic<bool> s_firing = false;        // that EPause is firing
    std::atomic<uint32_t> s_pauseManager = 0;  // the pause manager it made

    // A getter of the race (r3), on a copy of the hook's context with its
    // stack below the caller's (free at a function's entry).
    bool RaceGet(const PPCContext& ctx, uint8_t* base, uint32_t race, void (*get)(PPCContext&, uint8_t*))
    {
        PPCContext c = ctx;
        c.r1.u64 = ctx.r1.u32 - 0x100;
        c.r3.u64 = race;
        get(c, base);
        return (c.r3.u32 & 0xFF) != 0;
    }

    bool QuickRaceWithCops(const PPCContext& ctx, uint8_t* base)
    {
        const uint32_t status = PPC_LOAD_U32(bust::kRaceStatus);
        if (!status)
            return false;
        const uint32_t race = PPC_LOAD_U32(status + bust::kRaceParams);
        if (!race)
            return false;
        const uint32_t context = PPC_LOAD_U32(status + bust::kRaceContext);
        if (context == bust::kCareerContext)
            return false;
        const bool challenge = RaceGet(ctx, base, race, sub_823C2BC0);
        const bool cops = !challenge && RaceGet(ctx, base, race, sub_823C2A10);
        return bust::QuickRaceWithCops(true, context, challenge, cops);
    }
}

// The end of an NIS (r3: the NIS manager).
PPC_FUNC(sub_8253A258)
{
    const uint32_t nis = ctx.r3.u32;
    const bool arrest = nis && bust::ArrestNis(PPC_LOAD_U32(nis + bust::kNisType), PPC_LOAD_U8(nis + bust::kNisSkip)) &&
        QuickRaceWithCops(ctx, base);
    s_arrestNis.store(arrest, std::memory_order_relaxed);
    __imp__sub_8253A258(ctx, base);
    s_arrestNis.store(false, std::memory_order_relaxed);
}

// EPause(it, player, force).
PPC_FUNC(sub_824310C8)
{
    if (s_arrestNis.load(std::memory_order_relaxed))
    {
        s_arrestPause.store(ctx.r3.u32, std::memory_order_relaxed);
        static std::atomic<bool> s_said = false;
        if (!s_said.exchange(true))
        {
            fprintf(stderr, "[cops] busted in a Quick Race with cops: the pause menu stays until Restart or Exit (B and Back keep it)\n");
            fflush(stderr);
        }
    }
    __imp__sub_824310C8(ctx, base);
}

// EPause fires (r3: the event).
PPC_FUNC(sub_82431160)
{
    const bool arrest = ctx.r3.u32 != 0 && ctx.r3.u32 == s_arrestPause.load(std::memory_order_relaxed);
    if (arrest)
        s_arrestPause.store(0, std::memory_order_relaxed);
    s_firing.store(arrest, std::memory_order_relaxed);
    __imp__sub_82431160(ctx, base);
    s_firing.store(false, std::memory_order_relaxed);
}

// A new pause manager (r3 after: it).
PPC_FUNC(sub_82326668)
{
    __imp__sub_82326668(ctx, base);
    s_pauseManager.store(s_firing.load(std::memory_order_relaxed) ? ctx.r3.u32 : 0, std::memory_order_relaxed);
}

// The pause manager's B (r3: it).
PPC_FUNC(sub_82326890)
{
    const uint32_t manager = ctx.r3.u32;
    const bool arrestPause = manager != 0 && manager == s_pauseManager.load(std::memory_order_relaxed);
    if (bust::KeepMenu(arrestPause, arrestPause ? PPC_LOAD_U32(manager + bust::kPauseState) : 0))
        return;
    __imp__sub_82326890(ctx, base);
}
