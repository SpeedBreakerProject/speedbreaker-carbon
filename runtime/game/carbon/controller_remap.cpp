// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon's Settings > Controls > Controller (Most Wanted's
// game/controller_remap.cpp, GitHub #27, on Carbon's own code): the player's
// layout (game/carbon/controller_layout.h) given to the game as its own
// controller data. Built on feelbadinc's "Modern Gamepad Layouts" (Most
// Wanted's PR #109): the bindings are attrib data (class "controller",
// 0x2DEE1998: one collection per control type, "drive_analog" and the rest,
// and the HUD's, "hud" and "hud_analog"), and an attribute lookup's answer
// for a remapped action is our node. Carbon's code, as it differs from Most
// Wanted's:
//   - an Attrib::Gen::controller instance is made from a collection key by
//     sub_821D3568 (FindCollection, sub_82192B60, then a reference); every
//     use of a control type's or the HUD's data starts there: the player's
//     driving map (sub_821400E8 -> sub_824465B8), the HUD's (sub_823693A0,
//     sub_8253A728), and the controls picture's labels and the HUD's button
//     icons (sub_8230E490, sub_8230E260: "CTRL_" + the action's name, for
//     the action on each input);
//   - an input map is built by sub_824463E8 (holder, device, instance),
//     which returns at once while the holder has that device and that
//     collection, and else rebuilds it (sub_824470A8 asks the attribute
//     lookup sub_82190A08 for each of the game's 140 actions);
//   - a map's values are read by sub_82446690 (holder, device) every frame.
// With the layout at its default (every row the game's drive_analog), nothing
// here changes anything: each hook calls the original after one cached
// settings check (sub_821D3568, sub_824463E8) or one relaxed load
// (sub_82190A08, sub_82446690). Otherwise:
//   - every control type's collection (whichever the game's Options >
//     Controls has, both steering choices, every player's) is drive_analog's
//     (configuration 1, stick steering: steering on the left stick), and the
//     HUD's is "hud" (the stick types'): sub_821D3568 makes the instance from
//     that key;
//   - the lookups on those two collections answer the layout's records for
//     its actions; so the maps the game builds, the controls picture's labels
//     and the HUD's button icons all name the layout's buttons, by the game's
//     own code;
//   - the menus' collections are not touched: A, B and the rest keep their
//     menu meanings; mswheel (the game's own wheel type: the runtime always
//     reports a gamepad, hid/input.cpp XamInputGetCapabilities) neither;
//   - a change applies at once: each map rebuilds at the game's next call;
//   - the keyboard and a wheel keep the game's own bindings: where the game
//     reads player 1's maps (sub_82446690), their part of the state is read
//     by the map the game builds itself for that player, the controller's
//     by the layout's (game/controller_split.h). With no layout of ours ever
//     in effect this run, that hook calls the original after one load.
//
// NFSMW_CONTROLLER_LOG=1 logs every controller map the game builds (each
// action's key and records, and what replaced them); =all also builds every
// control type and both HUD maps once, at the first build (a diagnostic:
// the game's own bindings, all of them). Either, or =split alone, logs
// each action the keyboard's or wheel's part moves.
#include <stdafx.h>
#include <game/carbon/controller_layout.h>
#include <game/controller_split.h>
#include <hid/input.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <kernel/function.h>
#include <kernel/heap.h>
#include <kernel/memory.h>
#include <user/settings.h>

extern "C" PPC_FUNC(__imp__sub_821D3568);
extern "C" PPC_FUNC(__imp__sub_824463E8);
extern "C" PPC_FUNC(__imp__sub_82190A08);
extern "C" PPC_FUNC(__imp__sub_82446690);
PPC_FUNC(sub_8218BFD0);  // releases a collection (its reference count)
PPC_FUNC(sub_82447D58);  // the input devices: +4 how many, +8 + 4 * n device n (the dump only)

namespace
{
    namespace ctl = game::controller;

    // The control types' collections: the game's table at 0x82063840,
    // [configuration * 2 + stick steering], "drive" ... "drive7" and
    // "drive_analog" ... "drive7_analog" (lookup2 of the names: the controls
    // picture names them, 0x8207DCE8); index 15 (and 14) is "mswheel", the
    // game's wheel type, not taken. The HUD's table at 0x82063880 has
    // "hud_analog" for the D-pad types and "hud" for the stick ones.
    constexpr uint32_t kTypeCollections[] = { 0x73928352, 0xAD37E45A, 0x35229E26, 0x58341EC2, 0xEAA1761D,
        0x58CB8BB8, 0xE7901ECC, 0xCFA829CC, 0x80D3785A, 0x2BC75215, 0x38DF0650, 0xA783E9A0, 0x6012C8DE, 0xD4C4AF73 };
    constexpr uint32_t kDriveAnalog = 0xAD37E45A;  // "drive_analog": the game's default, and the layout's base
    constexpr uint32_t kMsWheel = 0x18F9A0EF;      // "mswheel"
    constexpr uint32_t kHudAnalog = 0xCAAE372F;    // "hud_analog" (the D-pad types': HUD actions on the left stick)
    constexpr uint32_t kHud = 0x26190AC6;          // "hud" (the stick types')
    constexpr uint32_t kHolderDevice = 616;        // the map holder: its device...
    constexpr uint32_t kHolderEnabled = 620;
    constexpr uint32_t kHolderList = 624;          // ...its entries' list...
    constexpr uint32_t kHolderInstance = 628;      // ...and its collection (an instance: +0 the collection)
    constexpr uint32_t kHolderSize = 0x300;        // past the last field the game's constructor sets (+664)
    constexpr uint32_t kEmptyLayout = 0x82FF3520;  // the instance's "no layout" (sub_824460C8, sub_82423958)

    enum class Map : uint8_t { Other, Type, Hud };

    Map MapOf(uint32_t key)
    {
        if (key == kHudAnalog || key == kHud)
            return Map::Hud;
        for (uint32_t c : kTypeCollections)
            if (c == key)
                return Map::Type;
        return Map::Other;
    }

    const char* MapName(Map m) { return m == Map::Type ? "driving" : m == Map::Hud ? "HUD" : "other"; }

    int LogLevel()
    {
        static const int level = [] {
            const char* v = std::getenv("NFSMW_CONTROLLER_LOG");
            if (!v || !*v || !strcmp(v, "0") || !strcmp(v, "split"))
                return 0;
            return !strcmp(v, "all") ? 2 : 1;
        }();
        return level;
    }

    // The layout in effect, re-read when any setting changes. Any thread.
    struct State
    {
        uint64_t generation = ~0ull;
        ctl::Layout layout = ctl::DefaultLayout();
        bool active = false;  // not the default: ours replaces the game's
    };
    std::atomic<bool> s_everActive = false;  // a layout of ours was in effect at some point this run
    std::atomic<bool> s_activeNow = false;   // ...and is now
    std::atomic<bool> s_lookupWatch = false; // the lookup's one test: in use now, or NFSMW_CONTROLLER_LOG
    std::atomic<uint64_t> s_dataLayout = 0;  // which layout our records hold (1 + packed inputs; 0: none yet)

    const State& Current()
    {
        thread_local State state;
        const uint64_t generation = settings::Generation();
        if (generation != state.generation)
        {
            state.generation = generation;
            state.layout = ctl::EffectiveLayout();
            state.active = !ctl::IsDefault(state.layout);
            if (state.active && !s_everActive.exchange(true))
                fprintf(stderr, "[controller] a layout of Settings > Controls > Controller is in use\n");
            s_activeNow.store(state.active, std::memory_order_relaxed);
            s_lookupWatch.store(state.active || LogLevel() != 0, std::memory_order_relaxed);
        }
        return state;
    }

    uint64_t Packed(const ctl::Layout& l)
    {
        uint64_t v = 1;
        for (ctl::Input i : l)
            v = v * 31 + uint64_t(i) + 1;
        return v;
    }

    uint32_t GuestAlloc(size_t size)
    {
        void* p = g_userHeap.Alloc(size);
        memset(p, 0, size);
        return g_memory.MapVirtual(p);
    }

    // The collections we have seen made (sub_821D3568: key -> collection), so
    // a lookup's instance says which collection it reads.
    std::mutex s_seenMutex;
    struct Seen { uint32_t key, collection; };
    std::vector<Seen> s_seen;
    std::atomic<uint32_t> s_driveAnalog = 0, s_hud = 0;  // their collections, once made

    void Saw(uint32_t key, uint32_t collection)
    {
        if (!collection)
            return;
        if (key == kDriveAnalog)
            s_driveAnalog.store(collection, std::memory_order_relaxed);
        else if (key == kHud)
            s_hud.store(collection, std::memory_order_relaxed);
        std::lock_guard lock(s_seenMutex);
        for (Seen& s : s_seen)
            if (s.key == key)
            {
                s.collection = collection;
                return;
            }
        s_seen.push_back({ key, collection });
    }

    uint32_t KeyOfCollection(uint32_t collection)
    {
        std::lock_guard lock(s_seenMutex);
        for (const Seen& s : s_seen)
            if (s.collection == collection)
                return s.key;
        return 0;
    }

    // The instance the last sub_821D3568 on this thread made, and from which
    // key the game asked for (before ours replaced it).
    thread_local uint32_t t_lastInstance = 0;
    thread_local uint32_t t_lastAsked = 0;

    // The map holders the game builds into (one per map and player), with
    // the layout each was built with: a holder whose map is from another
    // layout (or from before one of ours was ever in effect) rebuilds.
    struct Holder
    {
        uint32_t at;
        uint64_t layout;       // Packed, or 0 for the game's own
        uint32_t asked = 0;    // the collection key the game asked for at its last build (the split's own map)
        uint32_t own = 0;      // a holder of ours with the game's own map for the same player (the split's; 0: none yet)
        uint32_t ownBuf = 0;   // a guest instance buffer of ours for building it
    };
    std::mutex s_holdersMutex;
    std::vector<Holder> s_holders;

    // Whether the holder was built with another layout than `want` (and
    // records `want` and the key asked for).
    bool Stale(uint32_t at, uint64_t want, uint32_t asked)
    {
        std::lock_guard lock(s_holdersMutex);
        for (Holder& h : s_holders)
            if (h.at == at)
            {
                if (asked)
                    h.asked = asked;
                if (h.layout == want)
                    return false;
                h.layout = want;
                return true;
            }
        s_holders.push_back({ at, want, asked });
        return want != 0;
    }

    // A map that isn't ours is built into the holder (another collection's:
    // a menu's, say, in a holder the game made where a freed one of ours
    // was): from now on the address holds the game's own map.
    void GameOwn(uint32_t at)
    {
        std::lock_guard lock(s_holdersMutex);
        for (Holder& h : s_holders)
            if (h.at == at)
            {
                h.layout = 0;
                h.asked = 0;
            }
    }

    // Our attrib data, in guest memory, written for the layout: per attribute
    // a node ({key, data, ?, flags at +0xB}) and an array ({u16 count, u16
    // count, u16 record size, u16 0}, then the records: {the input's key,
    // its name, flag, deadzone, f16}).
    constexpr uint32_t kRecordSize = 20;
    constexpr uint32_t kMaxRecords = 2;
    struct Attribute
    {
        uint32_t key = 0;
        bool hud = false;
        uint32_t node = 0, array = 0;
        uint32_t count = 0;
    };
    std::vector<Attribute> s_attributes;  // built once, under s_dataMutex
    uint32_t s_names[ctl::kInputs] = {};
    std::mutex s_dataMutex;

    // The attributes and their records for `layout`. Under s_dataMutex.
    void WriteData(uint8_t* base, const ctl::Layout& layout)
    {
        if (s_attributes.empty())
        {
            for (size_t i = 0; i < ctl::kInputs; i++)
            {
                const char* name = ctl::kInputTable[i].attrib;
                const size_t len = strlen(name) + 1;
                s_names[i] = GuestAlloc(len);
                memcpy(base + s_names[i], name, len);
            }
            for (const ctl::ActionInfo& a : ctl::kActionTable)
            {
                const uint32_t key = ctl::hash::Key32(a.attrib);
                bool seen = false;
                for (const Attribute& at : s_attributes)
                    seen |= at.key == key;
                if (seen)
                    continue;
                Attribute at;
                at.key = key;
                at.hud = a.hud;
                at.node = GuestAlloc(16);
                at.array = GuestAlloc(8 + kRecordSize * kMaxRecords);
                s_attributes.push_back(at);
            }
        }
        for (Attribute& at : s_attributes)
        {
            at.count = 0;
            for (size_t i = 0; i < ctl::kActions; i++)
            {
                const ctl::ActionInfo& a = ctl::kActionTable[i];
                if (ctl::hash::Key32(a.attrib) != at.key || at.count >= kMaxRecords)
                    continue;
                const ctl::Input input = layout[i];
                const uint32_t r = at.array + 8 + kRecordSize * at.count++;
                PPC_STORE_U32(r + 0, ctl::hash::Key32(ctl::Info(input).attrib));
                PPC_STORE_U32(r + 4, s_names[size_t(input)]);
                PPC_STORE_U32(r + 8, a.flag);
                PPC_STORE_U32(r + 12, std::bit_cast<uint32_t>(ctl::RecordDeadzone(a, input)));
                PPC_STORE_U32(r + 16, std::bit_cast<uint32_t>(a.f16));
            }
            PPC_STORE_U16(at.array + 0, uint16_t(at.count));
            PPC_STORE_U16(at.array + 2, uint16_t(at.count));
            PPC_STORE_U16(at.array + 4, uint16_t(kRecordSize));
            PPC_STORE_U16(at.array + 6, 0);
        }
        s_dataLayout.store(Packed(layout), std::memory_order_release);
    }

    void EnsureData(uint8_t* base, const State& st)
    {
        if (s_dataLayout.load(std::memory_order_acquire) == Packed(st.layout))
            return;
        std::lock_guard lock(s_dataMutex);
        if (s_dataLayout.load(std::memory_order_acquire) != Packed(st.layout))
            WriteData(base, st.layout);
    }

    thread_local bool t_logging = false;  // a build of the dump (or NFSMW_CONTROLLER_LOG) runs on this thread
    thread_local bool t_gameOwn = false;  // the split builds the game's own map on this thread: no records of ours

    const char* GuestName(uint8_t* base, uint32_t at)
    {
        // Heap strings and the image's; anything else is not a name.
        if (at < 0x82000000u || at >= 0xC0000000u)
            return "?";
        const char* s = reinterpret_cast<const char*>(base + at);
        return strnlen(s, 24) < 24 ? s : "?";
    }

    // One record, raw: its first words, and +4 as a name.
    void LogRecord(uint8_t* base, uint32_t r, uint32_t size, std::string& line)
    {
        char buf[200];
        const uint32_t words = std::min<uint32_t>(size ? size / 4 : 5, 8);
        snprintf(buf, sizeof(buf), " [%s", GuestName(base, PPC_LOAD_U32(r + 4)));
        line += buf;
        for (uint32_t w = 0; w < words; w++)
        {
            const uint32_t v = PPC_LOAD_U32(r + 4 * w);
            if (w == 3 || w == 4)
                snprintf(buf, sizeof(buf), " %.3f", std::bit_cast<float>(v));
            else
                snprintf(buf, sizeof(buf), " %08X", v);
            line += buf;
        }
        line += "]";
    }

    // The lookup's result (out: {instance, ?, node, single value}) as the
    // builder walks it (sub_8218AA38's count, sub_82194C48's elements).
    void LogLookup(uint8_t* base, uint32_t out, uint32_t key, const char* what)
    {
        const uint32_t node = PPC_LOAD_U32(out + 8);
        const uint32_t single = PPC_LOAD_U32(out + 12);
        if (!node && !single)
            return;
        char buf[200];
        const uint8_t flags = node ? PPC_LOAD_U8(node + 0xB) : 0;
        const uint32_t instance = PPC_LOAD_U32(out);
        const uint32_t rel = instance ? PPC_LOAD_U32(instance + 4) : 0;
        snprintf(buf, sizeof(buf), "[controller]   %08X node %08X [%08X %08X %08X] flags %02X single %08X%s:", key, node,
            node ? uint32_t(PPC_LOAD_U32(node)) : 0, node ? uint32_t(PPC_LOAD_U32(node + 4)) : 0, node ? uint32_t(PPC_LOAD_U32(node + 8)) : 0,
            flags, single, what);
        std::string line = buf;
        if (single)
            LogRecord(base, single, 0, line);
        else if (node && (flags & 0x02) && !(flags & 0x20))
        {
            const uint32_t array = PPC_LOAD_U32(node + 4) + ((flags & 0x10) ? rel : 0);
            const uint32_t count = PPC_LOAD_U16(array + 2), size = PPC_LOAD_U16(array + 4);
            const uint32_t pad = (PPC_LOAD_U16(array + 6) & 0x8000) ? 8 : 0;
            snprintf(buf, sizeof(buf), " array %08X head %04X %04X %04X %04X", array, PPC_LOAD_U16(array), count, size, PPC_LOAD_U16(array + 6));
            line += buf;
            for (uint32_t i = 0; i < count && i < 8 && size; i++)
                LogRecord(base, array + 8 + pad + size * i, size, line);
        }
        else if (node && !(flags & 0x20))
        {
            const uint32_t value = (flags & 0x40) ? node + 4 : PPC_LOAD_U32(node + 4) + ((flags & 0x10) ? rel : 0);
            LogRecord(base, value, 0, line);
        }
        fprintf(stderr, "%s\n", line.c_str());
    }

    // A controller instance made by the game's own sub_821D3568 from `key`
    // into `buf` (guest), as sub_824465B8 makes one; Release gives it back.
    void MakeInstance(PPCContext& ctx, uint8_t* base, uint32_t buf, uint32_t key)
    {
        PPCContext c = ctx;
        c.r3.u64 = buf;
        c.r4.u64 = key;
        c.r5.u64 = 0;
        __imp__sub_821D3568(c, base);
        Saw(key, PPC_LOAD_U32(buf));
    }

    void ReleaseInstance(PPCContext& ctx, uint8_t* base, uint32_t buf)
    {
        const uint32_t collection = PPC_LOAD_U32(buf);
        if (!collection)
            return;
        PPCContext c = ctx;
        c.r3.u64 = collection;
        sub_8218BFD0(c, base);
        PPC_STORE_U32(buf, 0);
    }

    void Dump(PPCContext& ctx, uint8_t* base, uint32_t holder);
}

// Makes a controller instance (r3: it, 16 bytes) of the collection with key
// r4 (FindCollection(0x2DEE1998, r4), a reference taken; r5: 0). While a
// layout of ours is in use, a control type's key is drive_analog's and the
// HUD's is "hud": its lookups then answer the layout's records (below).
PPC_FUNC(sub_821D3568)
{
    const int log = LogLevel();
    if (log == 0 && !s_everActive.load(std::memory_order_relaxed) && !Current().active)
    {
        __imp__sub_821D3568(ctx, base);
        return;
    }
    const uint32_t buf = ctx.r3.u32;
    const uint32_t asked = ctx.r4.u32;
    const State& st = Current();
    const Map map = MapOf(asked);
    uint32_t key = asked;
    if (st.active && map != Map::Other)
    {
        EnsureData(base, st);
        key = map == Map::Type ? kDriveAnalog : kHud;
        ctx.r4.u64 = key;
    }
    __imp__sub_821D3568(ctx, base);
    Saw(key, PPC_LOAD_U32(buf));
    t_lastInstance = buf;
    t_lastAsked = asked;
}

// Builds an input map (r3: its holder) for a device (r4: its index) from a
// controller instance (r5: +0 its collection). The game calls it every frame
// for the player's map and the HUD's (twice: with the holder's own instance,
// then with one made from its table's key); it returns at once while the
// holder has that device and collection.
PPC_FUNC(sub_824463E8)
{
    const int log = LogLevel();
    if (log == 0 && !s_everActive.load(std::memory_order_relaxed) && !Current().active)
    {
        __imp__sub_824463E8(ctx, base);
        return;
    }
    const uint32_t holder = ctx.r3.u32;
    const uint32_t instance = ctx.r5.u32;
    if (log == 2)
    {
        static std::atomic<bool> s_dumped = false;
        if (!s_dumped.exchange(true))
            Dump(ctx, base, holder);
    }
    const State& st = Current();
    const uint32_t collection = instance ? uint32_t(PPC_LOAD_U32(instance)) : 0;
    // The key the game asked for: the instance it just made, else (the
    // holder's own instance) the one it last asked for.
    uint32_t asked = instance == t_lastInstance ? t_lastAsked : 0;
    const uint32_t key = KeyOfCollection(collection);
    const Map map = MapOf(asked ? asked : key);
    if (map == Map::Other)
    {
        // Only when the original builds (another device or collection: its
        // early-out's test); a call that keeps the holder's map keeps the
        // record as it is.
        if (s_everActive.load(std::memory_order_relaxed) &&
            (int32_t(ctx.r4.s32) != int32_t(PPC_LOAD_U32(holder + kHolderDevice)) || collection != PPC_LOAD_U32(holder + kHolderInstance)))
            GameOwn(holder);
        __imp__sub_824463E8(ctx, base);
        return;
    }
    const uint64_t want = st.active ? Packed(st.layout) : 0;
    if (st.active)
        EnsureData(base, st);  // before a rebuild: the records are this layout's
    if (Stale(holder, want, asked))
        PPC_STORE_U32(holder + kHolderDevice, 0x7FFFFFFF);  // built with another layout: the device "changed", build again
    const bool builds = int32_t(ctx.r4.s32) != int32_t(PPC_LOAD_U32(holder + kHolderDevice)) ||
                        collection != PPC_LOAD_U32(holder + kHolderInstance);
    if (builds && (log || st.active))
    {
        if (log)
            fprintf(stderr, "[controller] build %08X (asked %08X) for holder %08X (device %d, lr %08X)%s\n", key, asked, holder,
                int(ctx.r4.s32), uint32_t(ctx.lr), st.active ? ": the layout's" : "");
        else
            fprintf(stderr, "[controller] player %d's %s map: the layout (from %08X; the game asked for %08X)\n", int(ctx.r4.s32),
                MapName(map), key, asked);
    }
    t_logging = log != 0 && builds;
    __imp__sub_824463E8(ctx, base);
    t_logging = false;
}

// The attribute lookup (r3: the result {instance, ?, node, single value},
// r4: the instance, r5: the attribute key). On drive_analog's and the HUD's
// collections, while a layout of ours is in use, a remapped action's answer
// is our node: the original's fields, our array.
PPC_FUNC(sub_82190A08)
{
    const uint32_t out = ctx.r3.u32;
    const uint32_t instance = ctx.r4.u32;
    const uint32_t key = ctx.r5.u32;
    __imp__sub_82190A08(ctx, base);
    if (!s_lookupWatch.load(std::memory_order_relaxed))
        return;
    const bool logging = t_logging;
    if (t_gameOwn)
        return;
    const uint32_t collection = instance ? uint32_t(PPC_LOAD_U32(instance)) : 0;
    const bool hud = collection && collection == s_hud.load(std::memory_order_relaxed);
    const bool drive = collection && collection == s_driveAnalog.load(std::memory_order_relaxed);
    if (!s_activeNow.load(std::memory_order_relaxed) || !(hud || drive) || !s_dataLayout.load(std::memory_order_acquire))
    {
        if (logging)
            LogLookup(base, out, key, "");
        return;
    }
    std::lock_guard lock(s_dataMutex);
    for (const Attribute& at : s_attributes)
    {
        if (at.key != key || at.hud != hud)
            continue;
        if (logging)
            LogLookup(base, out, key, " (the game's)");
        const uint32_t original = PPC_LOAD_U32(out + 8);
        PPC_STORE_U32(at.node + 0, original ? uint32_t(PPC_LOAD_U32(original + 0)) : key);
        PPC_STORE_U32(at.node + 8, original ? uint32_t(PPC_LOAD_U32(original + 8)) : 0);
        PPC_STORE_U8(at.node + 0xB, ((original ? PPC_LOAD_U8(original + 0xB) : 0) & ~0x70) | 0x02);  // an array, at an address
        PPC_STORE_U32(at.node + 4, at.array);
        PPC_STORE_U32(out + 8, at.node);
        PPC_STORE_U32(out + 12, 0);
        if (logging)
            LogLookup(base, out, key, " (the layout's)");
        return;
    }
    if (logging)
        LogLookup(base, out, key, "");
}

namespace
{
    // NFSMW_CONTROLLER_LOG=all, once: every control type's and both HUD
    // collections built into the holder in turn, each lookup logged; then
    // the holder's device is made to read "changed", so the game's own build
    // follows at once.
    void Dump(PPCContext& ctx, uint8_t* base, uint32_t holder)
    {
        static const uint32_t buf = GuestAlloc(16);
        std::vector<uint32_t> keys(std::begin(kTypeCollections), std::end(kTypeCollections));
        keys.push_back(kMsWheel);
        keys.push_back(kHud);
        keys.push_back(kHudAnalog);
        for (uint32_t key : keys)
        {
            MakeInstance(ctx, base, buf, key);
            fprintf(stderr, "[controller] dump: %08X (collection %08X) for holder %08X (device %d)\n", key, uint32_t(PPC_LOAD_U32(buf)),
                holder, int(ctx.r4.s32));
            PPCContext c = ctx;
            c.r3.u64 = holder;
            c.r5.u64 = buf;
            PPC_STORE_U32(holder + kHolderDevice, 0x7FFFFFFF);
            t_logging = true;
            __imp__sub_824463E8(c, base);
            t_logging = false;
            ReleaseInstance(ctx, base, buf);
        }
        // The device's inputs: their keys (the records' +0 must equal one) and names.
        PPCContext d = ctx;
        sub_82447D58(d, base);
        const uint32_t devices = d.r3.u32;
        const int32_t index = int32_t(ctx.r4.s32);
        if (devices && index >= 0 && index < int32_t(PPC_LOAD_U32(devices + 4)))
        {
            const uint32_t device = PPC_LOAD_U32(devices + 4 * (index + 2));
            const uint32_t n = device ? std::min<uint32_t>(PPC_LOAD_U32(device + 1456), 32) : 0;
            const uint32_t inputs = device ? uint32_t(PPC_LOAD_U32(device + 24)) : 0;
            fprintf(stderr, "[controller] dump: device %d at %08X, port %u, %u inputs:", index, device, device ? uint32_t(PPC_LOAD_U32(device + 36)) : 0, n);
            for (uint32_t k = 0; k < n; k++)
            {
                const uint32_t key = PPC_LOAD_U32(inputs + 16 * k + 4);
                const ctl::split::DeviceInput* in = ctl::split::Find(key);
                fprintf(stderr, " %u:%u:%08X:%s", k, uint32_t(PPC_LOAD_U32(inputs + 16 * k)), key, in ? in->name : "?");
            }
            fprintf(stderr, "\n");
        }
        fprintf(stderr, "[controller] (the dump's builds end; the game's own follows)\n");
        PPC_STORE_U32(holder + kHolderDevice, 0x7FFFFFFF);
    }
}

// The keyboard and a wheel keep the game's own bindings (the split:
// game/controller_split.h has the rules).
namespace
{
    namespace split = ctl::split;

    // A map holder's entries (sub_824470A8 makes them, sub_82446690 reads
    // them): a list at +624, a ring whose head is its own end ({first, last,
    // count}; each entry's +0, the next), each entry {next, prev, flag,
    // deadzone, ?, action, the device input's number, last value, value}.
    constexpr uint32_t kEntryAction = 20;
    constexpr uint32_t kEntryInput = 24;
    constexpr uint32_t kEntryValue = 32;
    // The device (sub_82449BB0 sets it up, sub_82449D30 updates it): +24 its
    // inputs (16 bytes each: +4 the name's key, +12 where its value is), +36
    // the XInput port it reads, +1456 how many inputs.
    constexpr uint32_t kDeviceInputArray = 24;
    constexpr uint32_t kDevicePort = 36;
    constexpr uint32_t kDeviceInputCount = 1456;
    constexpr uint32_t kMaxDeviceInputs = 32;  // its value arrays hold 30

    float LoadFloat(uint8_t* base, uint32_t at) { return std::bit_cast<float>(uint32_t(PPC_LOAD_U32(at))); }
    void StoreFloat(uint8_t* base, uint32_t at, float v) { PPC_STORE_U32(at, std::bit_cast<uint32_t>(v)); }

    template <typename F>
    void ForEachEntry(uint8_t* base, uint32_t holder, F f)
    {
        const uint32_t list = PPC_LOAD_U32(holder + kHolderList);
        if (!list)
            return;
        uint32_t n = 0;
        for (uint32_t e = PPC_LOAD_U32(list); e && e != list && n < 4096; e = PPC_LOAD_U32(e), n++)
            f(e);
    }

    const char* InputName(uint8_t* base, uint32_t device, uint32_t input)
    {
        if (input >= std::min<uint32_t>(PPC_LOAD_U32(device + kDeviceInputCount), kMaxDeviceInputs))
            return "?";
        const split::DeviceInput* in = split::Find(PPC_LOAD_U32(PPC_LOAD_U32(device + kDeviceInputArray) + 16 * input + 4));
        return in ? in->name : "?";
    }

    bool SplitLog()
    {
        static const bool on = [] {
            const char* v = std::getenv("NFSMW_CONTROLLER_LOG");
            return v && *v && strcmp(v, "0") != 0;
        }();
        return on;
    }

    // The holder was built with a layout of ours; `own`, `ownBuf`, `asked`:
    // its own-map holder and buffer (if it has them yet), and the key the
    // game asked for.
    bool LayoutHolder(uint32_t at, uint32_t& own, uint32_t& ownBuf, uint32_t& asked)
    {
        std::lock_guard lock(s_holdersMutex);
        for (const Holder& h : s_holders)
            if (h.at == at)
            {
                own = h.own;
                ownBuf = h.ownBuf;
                asked = h.asked;
                return h.layout != 0;
            }
        return false;
    }

    void SetOwnHolder(uint32_t at, uint32_t own, uint32_t ownBuf)
    {
        std::lock_guard lock(s_holdersMutex);
        for (Holder& h : s_holders)
            if (h.at == at)
            {
                h.own = own;
                h.ownBuf = ownBuf;
            }
    }

    void ReadSplit(PPCContext& ctx, uint8_t* base, uint32_t holder, uint32_t device, uint32_t own, uint32_t ownBuf, uint32_t asked,
        const hid::Sources& src);
}

// Reads an input map's values (r3: its holder) from a device (r4: its
// inputs' values, 0..1) into the map's entries; the game calls it every
// frame for each map (sub_824469A8), then acts on what changed. With no
// layout of ours ever in effect this run, the original, after one load.
PPC_FUNC(sub_82446690)
{
    if (!s_everActive.load(std::memory_order_relaxed))
    {
        __imp__sub_82446690(ctx, base);
        return;
    }
    const uint32_t holder = ctx.r3.u32;
    const uint32_t device = ctx.r4.u32;
    uint32_t own = 0, ownBuf = 0, asked = 0;
    const bool layoutMap = LayoutHolder(holder, own, ownBuf, asked);
    const uint32_t port = device ? uint32_t(PPC_LOAD_U32(device + kDevicePort)) : ~0u;
    const hid::Sources src = hid::PlayerOneSources();
    if (!split::Wanted(true, layoutMap, port, src) || !asked)
    {
        __imp__sub_82446690(ctx, base);
        return;
    }
    ReadSplit(ctx, base, holder, device, own, ownBuf, asked, src);
}

namespace
{
    // A read of one of player 1's maps built with a layout of ours, while
    // the keyboard or a wheel holds something: the controller's part by the
    // layout's map (the holder), the keyboard's and wheel's by the game's
    // own map for the same player (a holder of ours: `own`), merged into
    // the holder's entries, which the game then acts on as it always does.
    void ReadSplit(PPCContext& ctx, uint8_t* base, uint32_t holder, uint32_t device, uint32_t own, uint32_t ownBuf, uint32_t asked,
        const hid::Sources& src)
    {
        if (!own)
        {
            own = GuestAlloc(kHolderSize);
            ownBuf = GuestAlloc(16);
            // As the game's constructor (sub_824460C8) leaves a holder: no
            // device, no list, no collection, enabled.
            PPC_STORE_U32(own + kHolderDevice, 0xFFFFFFFF);
            PPC_STORE_U32(own + kHolderEnabled, 1);
            PPC_STORE_U32(own + kHolderInstance + 4, kEmptyLayout);
            SetOwnHolder(holder, own, ownBuf);
            fprintf(stderr, "[controller] the keyboard's and the wheel's presses go by the game's own controls "
                            "(player 1's map, the game's %08X: its own map built beside it)\n", asked);
        }
        // The game's own map for the holder's device and the collection the
        // game asked for (whichever Control Type the player has), built by
        // the game's own code from the game's own instance; its early-out
        // keeps it while both stay.
        PPCContext call = ctx;
        PPCContext mk = ctx;
        mk.r3.u64 = ownBuf;
        mk.r4.u64 = asked;
        mk.r5.u64 = 0;
        __imp__sub_821D3568(mk, base);
        call.r3.u64 = own;
        call.r4.s64 = int32_t(PPC_LOAD_U32(holder + kHolderDevice));
        call.r5.u64 = ownBuf;
        t_gameOwn = true;
        __imp__sub_824463E8(call, base);
        t_gameOwn = false;
        ReleaseInstance(ctx, base, ownBuf);
        if (!PPC_LOAD_U32(own + kHolderList))
        {
            __imp__sub_82446690(ctx, base);
            return;
        }
        // The device's values (as the game read them from the merged state),
        // then each part's, each read by its map, then put back.
        const uint32_t count = std::min<uint32_t>(PPC_LOAD_U32(device + kDeviceInputCount), kMaxDeviceInputs);
        const uint32_t inputs = PPC_LOAD_U32(device + kDeviceInputArray);
        uint32_t at[kMaxDeviceInputs];
        float merged[kMaxDeviceInputs];
        const split::DeviceInput* what[kMaxDeviceInputs];
        for (uint32_t k = 0; k < count; k++)
        {
            at[k] = PPC_LOAD_U32(inputs + 16 * k + 12);
            what[k] = split::Find(PPC_LOAD_U32(inputs + 16 * k + 4));
            merged[k] = LoadFloat(base, at[k]);
        }
        auto read = [&](uint32_t map, float (*part)(float, const hid::Sources&, const split::DeviceInput*)) {
            for (uint32_t k = 0; k < count; k++)
                StoreFloat(base, at[k], part(merged[k], src, what[k]));
            PPCContext c = ctx;
            c.r3.u64 = map;
            c.r4.u64 = device;
            __imp__sub_82446690(c, base);
        };
        read(holder, split::ControllerValue);
        read(own, split::KeyboardValue);
        for (uint32_t k = 0; k < count; k++)
            StoreFloat(base, at[k], merged[k]);

        thread_local std::vector<split::Entry> layoutEntries, ownEntries;
        thread_local std::vector<uint32_t> layoutAt;
        layoutEntries.clear();
        ownEntries.clear();
        layoutAt.clear();
        ForEachEntry(base, holder, [&](uint32_t e) {
            layoutEntries.push_back({ int32_t(PPC_LOAD_U32(e + kEntryAction)), LoadFloat(base, e + kEntryValue) });
            layoutAt.push_back(e);
        });
        ForEachEntry(base, own, [&](uint32_t e) {
            ownEntries.push_back({ int32_t(PPC_LOAD_U32(e + kEntryAction)), LoadFloat(base, e + kEntryValue) });
        });
        const size_t lost = split::Merge(layoutEntries, ownEntries);
        for (size_t i = 0; i < layoutAt.size(); i++)
            StoreFloat(base, layoutAt[i] + kEntryValue, layoutEntries[i].value);
        if (lost)
        {
            static std::atomic<bool> s_told = false;
            if (!s_told.exchange(true))
                fprintf(stderr, "[controller] the keyboard's press of an action the layout's map doesn't bind: not passed on (the game's %08X)\n",
                    asked);
        }
        if (SplitLog())
        {
            // NFSMW_CONTROLLER_LOG: each action the keyboard's (or the wheel's)
            // part moves, where the game's own map has it and the layout's.
            thread_local std::vector<std::pair<uint64_t, float>> said;
            ForEachEntry(base, own, [&](uint32_t e) {
                const int32_t action = int32_t(PPC_LOAD_U32(e + kEntryAction));
                const float v = LoadFloat(base, e + kEntryValue);
                const uint64_t key = uint64_t(holder) << 32 | uint32_t(action) << 8 | (PPC_LOAD_U32(e + kEntryInput) & 0xFF);
                auto it = std::find_if(said.begin(), said.end(), [&](const auto& s) { return s.first == key; });
                const float before = it == said.end() ? 0.0f : it->second;
                if (std::max(v, 0.0f) == std::max(before, 0.0f))
                    return;
                if (it == said.end())
                    said.push_back({ key, v });
                else
                    it->second = v;
                std::string layoutOn;
                ForEachEntry(base, holder, [&](uint32_t l) {
                    if (int32_t(PPC_LOAD_U32(l + kEntryAction)) == action)
                        layoutOn += std::string(layoutOn.empty() ? "" : "+") + InputName(base, device, PPC_LOAD_U32(l + kEntryInput));
                });
                fprintf(stderr, "[controller] split: map %08X action %d, the game's own on %s: %.2f -> %.2f (the layout's map has it on %s)\n",
                    asked, action, InputName(base, device, PPC_LOAD_U32(e + kEntryInput)), std::max(before, 0.0f), std::max(v, 0.0f),
                    layoutOn.empty() ? "nothing" : layoutOn.c_str());
            });
        }
    }
}
