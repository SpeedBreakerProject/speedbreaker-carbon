// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon, busted in a Quick Race with cops (Quick Race Options > Cops
// On, game/carbon/quick_race_cops.h; speedbreaker-carbon #13). The hooks are
// game/carbon/quick_race_bust.cpp. What the game does when the arrest
// cutscene ends (sub_8253A258, the NIS manager's end of an NIS; the arrest
// is type 2 at +772 with the byte at +1018 clear) is decided by two front-end
// keys (store 3):
//   - 3042, no race (*0x82C64D90's race +27532 is empty: free roam): it quits
//     to the front end, EQuitToFE(11) (sub_824343A8): Career's bust, impound;
//   - 3016, a Challenge Series race (the race's flag 0x8000, sub_823C2BC0:
//     the "ChallengeSeriesRace" attribute): the race ends, EShowResults
//     (vtable 0x8208F720), after store 16's key 16018 is set;
//   - any other race but the prologue's "1.escape" (0x8207BE78): the pause
//     menu, forced, EPause(0, 1) (sub_824310C8; it fires as
//     FEManager::HandlePauseRequest(0, force 1, player), sub_82300140, whose
//     type 0 makes a FEPauseStateManager, sub_82326668, vtable 0x82082570).
// A Quick Race never had cops, so the last branch was never reached in a
// shipped game: it shows the pause menu (Restart, Exit, Photo, Options), but
// that menu, like every pause menu, closes on B (and Back): the front end
// sends PAD_BACK (0x911AB364, sub_8230D7D8) to the deepest state manager's
// slot 31 (+124, sub_82321648), the pause manager's sub_82326890, whose main
// state (0) leaves the pause. The race then runs on with the busted player's
// car stopped (or, after a car reset, racing again).
// The fix keeps the game's own branch and menu and leaves the menu only by
// its own items: in the pause the arrest opened in a Quick Race with cops,
// B and Back on the main menu do nothing; Restart, Exit, Photo and Options
// (and B inside them, back to the menu) are the game's. Career (its races
// are context 3 at the race status' +27528, sub_82408E18), Challenge Series,
// free roam and every other pause are unchanged.
//
// tests/carbon_quick_race_bust_test.cpp checks these facts against ppc-carbon/.
#pragma once
#include <cstdint>

namespace game::carbon_bust
{
    // The race status (GRaceStatus) and its fields.
    constexpr uint32_t kRaceStatus = 0x82C64D90;  // the pointer
    constexpr uint32_t kRaceContext = 27528;      // +0x6B88: 3 = Career
    constexpr uint32_t kRaceParams = 27532;       // +0x6B8C: the race (none in free roam)
    constexpr uint32_t kCareerContext = 3;

    // The NIS manager's end of an NIS (this = r3): the NIS type and the byte
    // that, set, skips the arrest's branches.
    constexpr uint32_t kNisType = 772, kNisSkip = 1018;
    constexpr uint32_t kArrestNis = 2;

    // The race's getters (r3 = the race): cops (flag 0x800, "CopsInRace") and
    // Challenge Series (flag 0x8000, "ChallengeSeriesRace").
    constexpr uint32_t kGetCopsInRace = 0x823C2A10;
    constexpr uint32_t kGetChallengeSeries = 0x823C2BC0;

    // FEPauseStateManager: its state (+4; 0 = the main menu).
    constexpr uint32_t kPauseState = 4;

    // The arrest's branch is the pause menu's: a race that is neither free
    // roam (no race) nor a Challenge Series race. (The prologue's "1.escape"
    // gets no menu at all; it is a Career race.)
    constexpr bool ArrestNis(uint32_t nisType, uint8_t skip)
    {
        return nisType == kArrestNis && skip == 0;
    }

    // A Quick Race with cops: not Career, not Challenge Series, cops on. Cops
    // in a race that isn't Career or a Challenge come only from the Quick
    // Race build (sub_82591E80 -> SetCopsInRace, sub_823C78C8), from the
    // Cops row.
    constexpr bool QuickRaceWithCops(bool race, uint32_t context, bool challenge, bool cops)
    {
        return race && context != kCareerContext && !challenge && cops;
    }

    // B (or Back) in the pause the arrest opened: kept on its main menu.
    constexpr bool KeepMenu(bool arrestPause, uint32_t pauseState)
    {
        return arrestPause && pauseState == 0;
    }

    // Attrib::StringHash32 (Bob Jenkins' lookup2, initval 0xABCDEF00): the
    // game's attribute names (the getters' keys).
    constexpr uint32_t AttribHash(const char* s)
    {
        uint32_t len = 0;
        while (s[len])
            len++;
        uint32_t a = 0x9E3779B9u, b = 0x9E3779B9u, c = 0xABCDEF00u;
        auto mix = [](uint32_t& a, uint32_t& b, uint32_t& c) {
            a -= b; a -= c; a ^= c >> 13;
            b -= c; b -= a; b ^= a << 8;
            c -= a; c -= b; c ^= b >> 13;
            a -= b; a -= c; a ^= c >> 12;
            b -= c; b -= a; b ^= a << 16;
            c -= a; c -= b; c ^= b >> 5;
            a -= b; a -= c; a ^= c >> 3;
            b -= c; b -= a; b ^= a << 10;
            c -= a; c -= b; c ^= b >> 15;
        };
        auto at = [&](uint32_t i) { return uint32_t(uint8_t(s[i])); };
        uint32_t i = 0, left = len;
        for (; left >= 12; i += 12, left -= 12)
        {
            a += at(i) | at(i + 1) << 8 | at(i + 2) << 16 | at(i + 3) << 24;
            b += at(i + 4) | at(i + 5) << 8 | at(i + 6) << 16 | at(i + 7) << 24;
            c += at(i + 8) | at(i + 9) << 8 | at(i + 10) << 16 | at(i + 11) << 24;
            mix(a, b, c);
        }
        c += len;
        auto tail = [&](uint32_t k) { return k < left ? at(i + k) : 0u; };
        c += tail(10) << 24 | tail(9) << 16 | tail(8) << 8;
        b += tail(7) << 24 | tail(6) << 16 | tail(5) << 8 | tail(4);
        a += tail(3) << 24 | tail(2) << 16 | tail(1) << 8 | tail(0);
        mix(a, b, c);
        return c;
    }
}
