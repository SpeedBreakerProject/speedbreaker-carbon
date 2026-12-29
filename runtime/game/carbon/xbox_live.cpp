// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// Settings > Fixes > Hide Xbox Live Entries for NFS: Carbon (GitHub
// speedbreaker-carbon #14): the menus without what needs Xbox Live, which
// only answers "Cannot connect to Xbox Live!" here (the marketplace nothing at
// all). Most Wanted's switch (game/fixes.cpp's HideXboxLiveEntry, one entry of
// its main menu) on Carbon's menus:
//   - the main menu (sub_82642DB0) makes its entries one after the other: new
//     (sub_821A3320), the entry's constructor (sub_8230EC78: text, id), and
//     the list takes it (sub_82313658). Hidden: Custom Match (id 5) and
//     Quick Match (id 4), the two online ones;
//   - Options (sub_8232F978) makes its pages' entries the same way. Hidden:
//     Xbox Live (id 7);
//   - so does the car shop's menu (sub_826577B8). Hidden: Xbox Live
//     Marketplace (id 5), its first one;
//   - Statistics (sub_8266F518) has a function that does all three steps
//     (sub_8267C858: the menu, text, id). Hidden: Leaderboard (id 4) and Xbox
//     Live Player Stats (id 6), the online ones; Race, Gameplay and Pursuit
//     are the player's own and stay.
// Which entry it is shows in the return address: both functions are called
// from one place for each. A hidden entry of the first three is deleted as the
// list would delete it with the menu (its first virtual function, with r4 = 1),
// so nothing of it is left; Statistics' two aren't made at all. No menu looks
// at the answer. What an entry does goes by its id, so the others don't change.
//
// A menu's last position is kept as a number and restored after the entries
// (sub_8230FFF0). If the row was changed in between, it may point past the
// last entry, by two at most; there the list has two empty rows of its own (half
// of its four visible ones, sub_823106B8), for which that function takes the
// last entry. So nothing needs doing for it.
//
// The car shop doesn't start on its first entry, the marketplace: it makes a
// kept position of 0, or none, 1: Performance. Without the marketplace
// Performance is 0 and 1 is Autosculpt, so the hook on the function that sets
// the position (sub_823127F8) looks the kept one up again, as the shop has just
// done, and gives the 0 back.
//
// Quick Race has races for Xbox Live alone: Pursuit Tag and Pursuit Knockout
// (types 14 and 15), ten of its map's 45; their Game Mode stands on Xbox Live
// and can't be changed. (The game's own Statistics leave out these two, too.)
//   - The map makes a list of its races (sub_822ED778) and their icons
//     (sub_822E8518), the career's first and then those that are only quick
//     races, where these ten are. About each it asks whether it is still locked
//     (sub_82219AC0, attribute 0): a locked one is in neither. Hidden: both
//     types count as locked in these two places. A type or an area without a
//     race is passed over by the game itself as the player goes through them,
//     and Random Race draws from the list.
//   - The map starts with the type and the area it was left with (-1: all). Had
//     it been left on Pursuit Tag before the row was changed, it would be empty
//     now, and the game reads the first icon unchecked. So the row counts from
//     the map's next start with all races, for the list and the icons alike.
//   - Game Mode goes round through Solo, Split Screen and Xbox Live
//     (sub_821FC8E0). Hidden: it goes past the last one, and one that was left
//     there goes back to Solo, the game's default, as the map starts.
//
// Four more screens have a button that needs Xbox Live, the last one of their
// bottom line. Hidden: its prompt isn't there, and the button does nothing.
//   - My Cars, on "Add new car to garage": Y Xbox Live Marketplace. (The button
//     never did anything there.) On a car the same prompt says Delete Car: so
//     it is hidden and shown as the screen goes from tile to tile
//     (sub_8265D358, which gives the prompts their words).
//   - Challenge Series: X Leaderboard; Reward Cards: Y Xbox Live Exclusive, the
//     cards only online play earns; Photo Mode: Y Take Photo, which sends the
//     photo to NeedforSpeed.com. The prompt is hidden as the screen is made
//     (sub_82309DB0, sub_8230A020, sub_8230A210), and the button's own function
//     is left out for as long as that screen is there.
// A part is hidden and shown the way the game does it itself, by its flags
// (sub_8265D358 with Photo Mode's prompt, which only a car has). Each screen's
// file has its bottom line twice, for wide and for 4:3 pictures; the game is
// always told of a wide one (gpu/imports_video.cpp).
//
// Not by the row but always: the main menu doesn't sign in to Xbox Live by
// itself. As it opens (sub_8266A580) it asks sub_8262E968, which says yes the
// first time in a session, and shows the sign-in screen (sub_823326A8). For a
// new player's name, or without one, that screen tries to connect: the name's
// number 15007 is still 1. It says "Cannot connect to Xbox Live!" and sets
// the number to 0, which lasts only once something saves the name again. So
// the message met a new player at the first start and at the ones after it.
// The answer is no instead, as the game has it itself whenever the main menu
// opens again. NFSMW_XBOX_LIVE_SIGN_IN=1 leaves the answer to the game.
#include <stdafx.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <kernel/function.h>
#include <kernel/memory.h>
#include <user/settings.h>

extern "C" PPC_FUNC(__imp__sub_82313658);
extern "C" PPC_FUNC(__imp__sub_8267C858);
extern "C" PPC_FUNC(__imp__sub_823127F8);
extern "C" PPC_FUNC(__imp__sub_823815A0);  // a name's hash
extern "C" PPC_FUNC(__imp__sub_822FACB8);  // the record of a menu's last position, by its name's hash, or 0
PPC_FUNC(sub_822FB9F0);  // an entry's deleting destructor (it, 1)
extern "C" PPC_FUNC(__imp__sub_822ED778);  // the map's list (it, the race it stands on, 1 = only count)
extern "C" PPC_FUNC(__imp__sub_82219AC0);  // a race's yes or no (the races, a place among them, where to, the race or 0, which)
extern "C" PPC_FUNC(__imp__sub_821FC8E0);  // Game Mode by one (the settings, 1 or -1, the race type)
PPC_FUNC(sub_82219FF0);  // a race's number (as above)
extern "C" PPC_FUNC(__imp__sub_8265D358);  // My Cars goes to a tile (its tiles)
extern "C" PPC_FUNC(__imp__sub_82309DB0);  // makes Challenge Series
extern "C" PPC_FUNC(__imp__sub_82646490);  // Challenge Series' messages (it, which)
extern "C" PPC_FUNC(__imp__sub_8230A020);  // makes Reward Cards
extern "C" PPC_FUNC(__imp__sub_8267B370);  // Reward Cards' Y
extern "C" PPC_FUNC(__imp__sub_8230A210);  // makes Photo Mode, and the view of a crew member's car
extern "C" PPC_FUNC(__imp__sub_8232E728);  // Photo Mode's Y
extern "C" PPC_FUNC(__imp__sub_8262E968);  // whether the main menu signs in to Xbox Live by itself
PPC_FUNC(sub_822F7A60);  // a screen's part (the name of the screen's file, the hash of the part's name), or 0

namespace
{
    // Where the list's function (or Statistics' own) returns to, by entry.
    constexpr uint32_t kCustomMatch = 0x82642F58;  // the main menu's CUSTOM MATCH
    constexpr uint32_t kQuickMatch = 0x82642FA8;   // the main menu's QUICK MATCH
    constexpr uint32_t kXboxLive = 0x8232FC04;     // Options' XBOX LIVE
    constexpr uint32_t kMarketplace = 0x8265782C;  // the car shop's XBOX LIVE MARKETPLACE
    constexpr uint32_t kLeaderboard = 0x8266F598;  // Statistics' LEADERBOARD
    constexpr uint32_t kPlayerStats = 0x8266F5AC;  // Statistics' XBOX LIVE PLAYER STATS

    // Where the car shop's start returns to, once its entries are there.
    constexpr uint32_t kShopStart = 0x82657A14;

    // Quick Race's map: where it asks for its list as it starts, and where its
    // list and its icons ask whether a race of the second kind is locked.
    constexpr uint32_t kMapStart = 0x8232C950;
    constexpr uint32_t kListAsks = 0x822EDDB4;
    constexpr uint32_t kIconAsks = 0x822E90D8;
    constexpr uint32_t kRaceType = 26;  // the race's number that is its type
    constexpr uint32_t kPursuitTag = 14;
    constexpr uint32_t kPursuitKnockout = 15;
    std::atomic<bool> s_mapHides = false;  // as the map last started with all races

    // Game Mode in the settings of a race type (40 bytes each, in the profile).
    constexpr uint32_t kProfiles = 0x82C64AD0;
    constexpr uint32_t kGameModeSolo = 0;
    constexpr uint32_t kGameModeXboxLive = 2;
    uint32_t GameModeOf(uint8_t* base, uint32_t raceType)
    {
        const uint32_t profile = PPC_LOAD_U32(PPC_LOAD_U32(PPC_LOAD_U32(kProfiles) + 212));
        return profile + 0x2B0A8 + 40 * raceType + 15;
    }

    // The buttons for Xbox Live, by the hashes of their parts' names.
    constexpr uint32_t kMarketplacePrompt = 0xB2E4578C;  // My Cars: Y and its words
    constexpr uint32_t kLeaderboardPrompt = 0xB43E5844;  // Challenge Series: X and its words
    constexpr uint32_t kExclusivePrompt = 0x6D3A748B;    // Reward Cards: Y and its words
    constexpr uint32_t kTakePhotoWords = 0xBB04C2D5;     // Photo Mode: the words,
    constexpr uint32_t kTakePhotoButton = 0x6B2C9C54;    // and Y
    constexpr uint32_t kPressedX = 0xC519BFC3;           // a screen's message for X
    std::atomic<bool> s_challengeHides = false, s_rewardsHide = false, s_photoHides = false;  // as each was made

    // Hides a part of a screen, or shows it again (the name of the screen's
    // file is at +12); false: it has none of that name.
    bool HidePart(const PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t name, bool hide = true)
    {
        PPCContext c = ctx;
        c.r1.u64 = c.r1.u32 - 0x100;
        c.r3.u64 = PPC_LOAD_U32(screen + 12);
        c.r4.u64 = name;
        sub_822F7A60(c, base);
        const uint32_t part = c.r3.u32;
        if (!part)
            return false;
        const uint32_t flags = PPC_LOAD_U32(part + 28);
        if (bool(flags & 1) != hide)
            PPC_STORE_U32(part + 28, (flags & ~1u) | (hide ? 0x02400001 : 0x02400000));
        return true;
    }

    // The position kept for a menu, 0 when there is none (the menu's name is at
    // +12, the position at +4 of its record). Neither function calls another
    // or writes anything.
    uint32_t KeptPosition(PPCContext& ctx, uint8_t* base, uint32_t menu)
    {
        PPCContext c = ctx;
        c.r3.u64 = PPC_LOAD_U32(menu + 12);
        __imp__sub_823815A0(c, base);
        __imp__sub_822FACB8(c, base);
        return c.r3.u32 ? PPC_LOAD_U8(c.r3.u32 + 4) : 0;
    }

    bool Hidden()
    {
        return settings::GetBool(settings::Id::HideXboxLiveEntry);
    }
}

// A menu's list takes an entry (r3 = the menu, r4 = the entry or 0).
PPC_FUNC(sub_82313658)
{
    const uint32_t from = uint32_t(ctx.lr);
    if ((from == kCustomMatch || from == kQuickMatch || from == kXboxLive || from == kMarketplace) && ctx.r4.u32 && Hidden())
    {
        ctx.r3.u64 = ctx.r4.u32;
        ctx.r4.u64 = 1;
        sub_822FB9F0(ctx, base);
        return;
    }
    __imp__sub_82313658(ctx, base);
}

// Statistics makes an entry and adds it (r3 = the menu, r4 = the text, r5 = the id).
PPC_FUNC(sub_8267C858)
{
    const uint32_t from = uint32_t(ctx.lr);
    if ((from == kLeaderboard || from == kPlayerStats) && Hidden())
        return;
    __imp__sub_8267C858(ctx, base);
}

// A menu goes to a position (r3 = the menu, r4 = the position).
PPC_FUNC(sub_823127F8)
{
    const uint32_t from = uint32_t(ctx.lr);
    if (from == kShopStart && Hidden() && KeptPosition(ctx, base, ctx.r3.u32) == 0)
        ctx.r4.u64 = 0;
    __imp__sub_823127F8(ctx, base);
}

// The map's list (r3 = it): as the map starts, the type and the area it was
// left with are in it already.
PPC_FUNC(sub_822ED778)
{
    const uint32_t list = ctx.r3.u32;
    if (uint32_t(ctx.lr) == kMapStart)
    {
        const bool hides = Hidden();
        if (PPC_LOAD_U32(list + 212) == 0xFFFFFFFF && PPC_LOAD_U32(list + 220) == 0xFFFFFFFF)
            s_mapHides.store(hides, std::memory_order_relaxed);
        for (uint32_t raceType = 0; hides && raceType < kPursuitTag; raceType++)
        {
            const uint32_t mode = GameModeOf(base, raceType);
            if (PPC_LOAD_U8(mode) == kGameModeXboxLive)
                PPC_STORE_U8(mode, kGameModeSolo);
        }
    }
    __imp__sub_822ED778(ctx, base);
}

// Whether a race is locked, among others (r5 = where the answer goes, r7 = 0).
PPC_FUNC(sub_82219AC0)
{
    const uint32_t from = uint32_t(ctx.lr);
    if ((from != kListAsks && from != kIconAsks) || !s_mapHides.load(std::memory_order_relaxed))
    {
        __imp__sub_82219AC0(ctx, base);
        return;
    }
    const uint32_t locked = ctx.r5.u32;
    PPCContext c = ctx;
    __imp__sub_82219AC0(ctx, base);
    // The type, by a call of its own: a frame below the caller's, the answer in it.
    c.r1.u64 = c.r1.u32 - 0x100;
    const uint32_t type = c.r1.u32 + 0xC0;
    PPC_STORE_U32(type, 0);
    c.r5.u64 = type;
    c.r7.u64 = kRaceType;
    sub_82219FF0(c, base);
    if (PPC_LOAD_U32(type) == kPursuitTag || PPC_LOAD_U32(type) == kPursuitKnockout)
        PPC_STORE_U8(locked, 1);
}

// Quick Race Options' Game Mode, one further or back (r4, r5 = the race type).
PPC_FUNC(sub_821FC8E0)
{
    const PPCRegister step = ctx.r4, raceType = ctx.r5;
    __imp__sub_821FC8E0(ctx, base);
    if (step.u32 && Hidden() && PPC_LOAD_U8(GameModeOf(base, raceType.u32)) == kGameModeXboxLive)
    {
        ctx.r4 = step;
        ctx.r5 = raceType;
        __imp__sub_821FC8E0(ctx, base);
    }
}

// My Cars goes to a tile (r3 = its tiles, the screen's +40; the tile at +24,
// a car's number or -1 for "Add new car to garage" at its +28).
PPC_FUNC(sub_8265D358)
{
    const uint32_t tiles = ctx.r3.u32;
    __imp__sub_8265D358(ctx, base);
    const bool add = PPC_LOAD_U32(PPC_LOAD_U32(tiles + 24) + 28) == 0xFFFFFFFF;
    HidePart(ctx, base, tiles - 40, kMarketplacePrompt, add && Hidden());
}

// Challenge Series is made (the answer: the screen, 0 without memory for it).
PPC_FUNC(sub_82309DB0)
{
    __imp__sub_82309DB0(ctx, base);
    const uint32_t screen = ctx.r3.u32;
    s_challengeHides = screen && Hidden() && HidePart(ctx, base, screen, kLeaderboardPrompt);
}

// Challenge Series gets a message (r4).
PPC_FUNC(sub_82646490)
{
    if (ctx.r4.u32 == kPressedX && s_challengeHides)
        return;
    __imp__sub_82646490(ctx, base);
}

// Reward Cards is made, at the start and for the other page.
PPC_FUNC(sub_8230A020)
{
    __imp__sub_8230A020(ctx, base);
    const uint32_t screen = ctx.r3.u32;
    s_rewardsHide = screen && Hidden() && HidePart(ctx, base, screen, kExclusivePrompt);
}

// Reward Cards' Y: the other page.
PPC_FUNC(sub_8267B370)
{
    if (!s_rewardsHide)
        __imp__sub_8267B370(ctx, base);
}

// Photo Mode is made, or, by the same function, the view of a crew member's
// car, where Y is for the camera.
PPC_FUNC(sub_8230A210)
{
    __imp__sub_8230A210(ctx, base);
    const uint32_t screen = ctx.r3.u32;
    bool hides = screen && Hidden() && std::strcmp(reinterpret_cast<const char*>(base + PPC_LOAD_U32(screen + 12)), "FePhotoMode.fng") == 0;
    hides = hides && HidePart(ctx, base, screen, kTakePhotoWords) && HidePart(ctx, base, screen, kTakePhotoButton);
    s_photoHides = hides;
}

// Photo Mode's Y: Take Photo.
PPC_FUNC(sub_8232E728)
{
    if (!s_photoHides)
        __imp__sub_8232E728(ctx, base);
}

// The main menu opens: does it sign in to Xbox Live by itself? (Asked nowhere else.)
PPC_FUNC(sub_8262E968)
{
    static const bool gamesOwn = [] {
        const char* v = std::getenv("NFSMW_XBOX_LIVE_SIGN_IN");
        const bool on = v && std::atoi(v) != 0;
        if (on)
            fprintf(stderr, "[live] NFSMW_XBOX_LIVE_SIGN_IN=1: the main menu signs in to Xbox Live as the game has it\n");
        return on;
    }();
    __imp__sub_8262E968(ctx, base);
    if (!gamesOwn)
        ctx.r3.u64 = 0;
}
