// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon's Quick Race Options > Cops (game/carbon/quick_race_cops.h):
// the row the game never shows, on the setting it already keeps and races
// already use. Hooks:
//   - the three setups of the race types with Traffic Level (sub_82644D70,
//     sub_82644B90, sub_82645280): after the game's rows, the Cops row, made
//     as the game's factory (sub_82645330) makes its On/Off rows: the
//     widget (sub_826438E8) on key 5093, enabled, in a list item
//     (sub_8230F278) added to the screen's list (sub_82313658). Circuit's
//     (sub_82644D70) is made here, as the game's, without Tracking Mode: the
//     layout has ten row slots and Circuit has ten rows (quick_race_cops.h).
//     A row that finds no slot is deleted by the list with its widget: the
//     row is remembered only if the list kept it. The screen
//     keeps its rows in a 10-entry array (+0x16C, the end of its 0x194
//     bytes): the Cops row is not in it, so it is remembered here; its list
//     item owns it (and deletes it with the list), as every row's;
//   - the screen's rules (sub_82643EC0, run as the screen sets up and after
//     every change): then the Cops row's, KeepOff;
//   - the screen's setup (sub_826449E0) and destructor (sub_82643E58): the
//     remembered row is forgotten.
// Everything else is the game's: the row shows and changes the setting with
// the store's Get and Change, the profile keeps it per race type (it is
// saved with the other options), and the race is built with it.
// NFSMW_QR_COPS=0: no row (the setting stays as the profile has it).
#include <stdafx.h>
#include <game/carbon/quick_race_cops.h>

#include <atomic>
#include <cstdlib>

#include <cpu/indirect.h>
#include <kernel/function.h>
#include <kernel/memory.h>

extern "C" PPC_FUNC(__imp__sub_82644D70);  // race type 1's rows
extern "C" PPC_FUNC(__imp__sub_82644B90);  // race types 2, 8 and 12's
extern "C" PPC_FUNC(__imp__sub_82645280);  // race type 7's
extern "C" PPC_FUNC(__imp__sub_82643EC0);  // the screen's rules
extern "C" PPC_FUNC(__imp__sub_826449E0);  // the screen's setup
extern "C" PPC_FUNC(__imp__sub_82643E58);  // the screen's destructor
PPC_FUNC(sub_821A3320);  // operator new (size, 0, 0, 0)
PPC_FUNC(sub_826438E8);  // the On/Off widget's constructor (it, &title, key)
PPC_FUNC(sub_8230F278);  // a list item's constructor (it, name, widget)
PPC_FUNC(sub_82313658);  // the screen adds a list item
PPC_FUNC(sub_82645330);  // the screen's row factory (screen, slot, &enabled, type)

namespace
{
    namespace cops = game::carbon_cops;

    const bool s_enabled = [] {
        const char* v = std::getenv("NFSMW_QR_COPS");
        const bool on = !(v && v[0] == '0');
        if (!on)
            fprintf(stderr, "[cops] NFSMW_QR_COPS=0: no Cops row in Quick Race Options\n");
        return on;
    }();

    // The Cops row's widget and its screen (guest addresses; 0: none). The
    // front end's thread only.
    std::atomic<uint32_t> s_screen = 0;
    std::atomic<uint32_t> s_widget = 0;

    // Guest calls from a hook: a copy of the hook's context, its stack below
    // the caller's (free at a function's entry), the arguments' scratch at
    // the top of that frame, above anything a callee writes into its
    // caller's frame (its argument save area, below +0x60).
    constexpr uint32_t kFrame = 0x100;
    constexpr uint32_t kScratch = 0xC0;

    PPCContext Frame(const PPCContext& ctx)
    {
        PPCContext c = ctx;
        c.r1.u64 = ctx.r1.u32 - kFrame;
        return c;
    }

    uint32_t Scratch(const PPCContext& ctx)
    {
        return ctx.r1.u32 - kFrame + kScratch;
    }

    void CallVirtual(PPCContext& c, uint8_t* base, uint32_t object, uint32_t slot)
    {
        const uint32_t vtable = PPC_LOAD_U32(object);
        c.r3.u64 = object;
        // Checked: a bad target is reported as a guest address, not run.
        PPCCallIndirect(c, base, PPC_LOAD_U32(vtable + slot));
    }

    uint32_t Store(uint8_t* base, uint32_t key)
    {
        return PPC_LOAD_U32(cops::kStoreTable + 4 * (key / 1000));
    }

    // The store's Get (key, &value, race type, -1, -1): false if it has none.
    bool Get(const PPCContext& ctx, uint8_t* base, uint32_t key, uint32_t raceType, uint32_t& value)
    {
        const uint32_t store = Store(base, key);
        if (!store)
            return false;
        PPCContext c = Frame(ctx);
        const uint32_t out = Scratch(ctx);
        PPC_STORE_U32(out, 0);
        c.r4.u64 = key;
        c.r5.u64 = out;
        c.r6.u64 = raceType;
        c.r7.s64 = -1;
        c.r8.s64 = -1;
        CallVirtual(c, base, store, cops::kStoreGet);
        value = PPC_LOAD_U32(out);
        return (c.r3.u32 & 0xFF) != 0;
    }

    void Set(const PPCContext& ctx, uint8_t* base, uint32_t key, uint32_t raceType, uint32_t value)
    {
        const uint32_t store = Store(base, key);
        if (!store)
            return;
        PPCContext c = Frame(ctx);
        c.r4.u64 = key;
        c.r5.u64 = value;
        c.r6.u64 = raceType;
        c.r7.s64 = -1;
        c.r8.s64 = -1;
        CallVirtual(c, base, store, cops::kStoreSet);
    }

    // The Cops row, after the setup's own rows (as the factory makes an
    // On/Off row: sub_82645330's cases 3, 6 and 7).
    void AddRow(const PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        if (!s_enabled || !screen)
            return;
        const uint32_t raceType = PPC_LOAD_U32(screen + cops::kScreenRaceType);
        if (!cops::HasCopsRow(raceType))
            return;
        // The list's items (+0x24: one more than the rows) and the rows bound
        // to the layout's slots (+0x28), before and after: a row with no
        // slot is deleted by the list (the count stays).
        const uint32_t list = screen + cops::kScreenList;
        const uint32_t countAt = list + cops::kListCount;
        const uint32_t before = PPC_LOAD_U32(countAt);
        const uint32_t boundBefore = PPC_LOAD_U32(list + 0x28);

        PPCContext c = Frame(ctx);
        c.r3.u64 = cops::kToggleSize;
        c.r4.u64 = 0;
        c.r5.u64 = 0;
        c.r6.u64 = 0;
        sub_821A3320(c, base);
        const uint32_t widget = c.r3.u32;
        if (!widget)
            return;

        const uint32_t title = Scratch(ctx);
        PPC_STORE_U32(title, cops::kCopsText);
        c = Frame(ctx);
        c.r3.u64 = widget;
        c.r4.u64 = title;
        c.r5.u64 = cops::kCopsKey;
        sub_826438E8(c, base);

        c = Frame(ctx);
        c.r4.u64 = 1;  // enabled, as the factory passes
        CallVirtual(c, base, widget, cops::kWidgetEnable);

        c = Frame(ctx);
        c.r3.u64 = cops::kListItemSize;
        c.r4.u64 = 0;
        c.r5.u64 = 0;
        c.r6.u64 = 0;
        sub_821A3320(c, base);
        const uint32_t item = c.r3.u32;
        if (!item)
            return;  // as the factory: the widget is lost with the allocation

        c = Frame(ctx);
        c.r3.u64 = item;
        c.r4.u64 = cops::kRowName;
        c.r5.u64 = widget;
        sub_8230F278(c, base);

        c = Frame(ctx);
        c.r3.u64 = screen;
        c.r4.u64 = item;
        sub_82313658(c, base);
        const uint32_t after = PPC_LOAD_U32(countAt);
        fprintf(stderr, "[cops] Quick Race Options (race type %u): list items %u -> %u, bound %u -> %u, +0x2C %d\n", raceType,
            before, after, boundBefore, PPC_LOAD_U32(list + 0x28), int32_t(PPC_LOAD_U32(list + 0x2C)));
        fflush(stderr);
        if (after != before + 1)
        {
            // The list deleted the row (and its widget): nothing to remember.
            fprintf(stderr, "[cops] Quick Race Options (race type %u): the list didn't keep the Cops row\n", raceType);
            return;
        }

        s_screen.store(screen, std::memory_order_relaxed);
        s_widget.store(widget, std::memory_order_relaxed);

        uint32_t value = 0;
        Get(ctx, base, cops::kCopsKey, raceType, value);
        fprintf(stderr, "[cops] Quick Race Options: a Cops row (race type %u, cops %s)\n", raceType, value ? "on" : "off");
        fflush(stderr);
    }

    // The Cops row's rule, after the screen's own (its sub_82645C48 locks a
    // row: Disable, then Refresh; sub_82645CB8 unlocks it: SetEnabled(true),
    // then Refresh).
    void Rules(const PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        const uint32_t widget = s_widget.load(std::memory_order_relaxed);
        if (!widget || screen != s_screen.load(std::memory_order_relaxed))
            return;
        const uint32_t raceType = PPC_LOAD_U32(screen + cops::kScreenRaceType);
        static std::atomic<uint32_t> s_ruled = 0;
        if (s_ruled.exchange(widget) != widget)
        {
            fprintf(stderr, "[cops] rules for the Cops row (widget %08X, vtable %08X)\n", widget, uint32_t(PPC_LOAD_U32(widget)));
            fflush(stderr);
        }
        uint32_t gameMode = 0, tracking = 0;
        Get(ctx, base, cops::kGameModeKey, raceType, gameMode);
        Get(ctx, base, cops::kTrackingKey, raceType, tracking);
        PPCContext c = Frame(ctx);
        if (cops::KeepOff(gameMode, tracking))
        {
            Set(ctx, base, cops::kCopsKey, raceType, 0);
            CallVirtual(c, base, widget, cops::kWidgetDisable);
        }
        else
        {
            c.r4.u64 = 1;
            CallVirtual(c, base, widget, cops::kWidgetEnable);
        }
        c = Frame(ctx);
        CallVirtual(c, base, widget, cops::kWidgetRefresh);
    }

    void Forget(uint32_t screen)
    {
        if (screen == s_screen.load(std::memory_order_relaxed))
        {
            s_widget.store(0, std::memory_order_relaxed);
            s_screen.store(0, std::memory_order_relaxed);
        }
    }
}

// The setups (r3: the screen): the game's rows, then the Cops row.
// Circuit's: its rows as the game's setup asks for them, but Tracking Mode
// (its slot stays empty: the screen's rules skip an empty slot), Circuit
// kept Unranked, then the Cops row in the tenth slot.
PPC_FUNC(sub_82644D70)
{
    const uint32_t screen = ctx.r3.u32;
    if (!s_enabled || !screen)
    {
        __imp__sub_82644D70(ctx, base);
        return;
    }
    for (uint32_t type : cops::kCircuitRows)
    {
        if (type == cops::kTrackingRow)
            continue;
        PPCContext c = Frame(ctx);
        const uint32_t enabled = Scratch(ctx);
        PPC_STORE_U8(enabled, 1);
        c.r3.u64 = screen;
        c.r4.u64 = type;
        c.r5.u64 = enabled;
        c.r6.u64 = type;
        sub_82645330(c, base);
    }
    Set(ctx, base, cops::kTrackingKey, PPC_LOAD_U32(screen + cops::kScreenRaceType), 0);
    AddRow(ctx, base, screen);
}

PPC_FUNC(sub_82644B90)
{
    const uint32_t screen = ctx.r3.u32;
    __imp__sub_82644B90(ctx, base);
    AddRow(ctx, base, screen);
}

PPC_FUNC(sub_82645280)
{
    const uint32_t screen = ctx.r3.u32;
    __imp__sub_82645280(ctx, base);
    AddRow(ctx, base, screen);
}

// The screen's rules (r3: the screen).
PPC_FUNC(sub_82643EC0)
{
    const uint32_t screen = ctx.r3.u32;
    __imp__sub_82643EC0(ctx, base);
    Rules(ctx, base, screen);
}

// The screen's setup (r3: the screen): its rows are made anew.
PPC_FUNC(sub_826449E0)
{
    Forget(ctx.r3.u32);
    __imp__sub_826449E0(ctx, base);
}

// The screen's destructor (r3: the screen): its list deletes the rows.
PPC_FUNC(sub_82643E58)
{
    Forget(ctx.r3.u32);
    __imp__sub_82643E58(ctx, base);
}
