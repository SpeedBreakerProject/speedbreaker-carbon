// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon's Quick Race Options > Cops (On/Off): police in a quick race
// (the hooks are game/carbon/quick_race_cops.cpp). The game has the whole
// feature but the row: the menu never shows it. What is there:
//   - each race type's quick-race settings are a 40-byte record in the
//     profile (*(*(*0x82C64AD0 + 0xD4)) + 0x2B0A8 + 40 * race type; 15 of
//     them, defaults by sub_821D3860: cops +0xC = 0, heat +9 = 1), read and
//     changed through settings store 5 (*0x82B887A4, vtable 0x820701A4:
//     Get +0x18 = sub_821F8280, Set +0x1C = sub_821F8EC0, Change +0x20 =
//     sub_821F9BB8), by key: 5093 is the cops byte (Change flips it, as
//     5092 flips Catch Up's), 5087 the heat (Change cycles 0..3);
//   - a quick race (sub_82591B70, mode 7) builds its GRaceCustom from that
//     record (sub_82591E80): SetCopsInRace(record +0xC) (sub_823C78C8: the
//     race index's flag 0x800 and the "CopsInRace" attribute, which
//     GRaceParameters::GetCopsInRace, sub_823C2A10, reads for the AI, the
//     cop cars and their sounds), and with cops on, the heat (+9) as its
//     ForceHeatLevel (committed by sub_823C6FA8);
//   - the text: "Cops" (0x2839A51E, translated in all 13 of the disc's
//     languages), "On" and "Off" (0x417B2604, 0x70DFE5C2).
// The menu (FeQuickRaceOptions, the screen at *0x82C65924, 0x194 bytes)
// builds its rows per race type (sub_826449E0 calls one of ten setups; each
// asks the factory sub_82645330 for its rows: 0 Game Mode, 1 Tracking Mode,
// 2 Laps, 3 Crew member, 4 Traffic Level, 5 AI Opponents, 6 Catch Up, 7 NOS,
// 8 Shadow, 9 Difficulty). The Cops row is the game's own On/Off widget
// (sub_826438E8's class, 0x820B9208: it shows Get(key) as On or Off and
// changes it with Change(key)) on key 5093, added last, in the race types
// that have Traffic Level (city races): 1 (setup sub_82644D70), 2, 8 and 12
// (sub_82644B90) and 7 (sub_82645280). The screen's own rules
// (sub_82643EC0, after every change) lock rows for split screen (Game Mode,
// key 5090, = 1) and Tracking Mode (key 5097 = 1); Cops is locked to Off
// there too (KeepOff).
//
// tests/carbon_quick_race_cops_test.cpp checks these facts against ppc-carbon/.
#pragma once
#include <cstdint>

namespace game::carbon_cops
{
    // Settings store 5's keys (store = key / 1000).
    constexpr uint32_t kCopsKey = 5093;      // record +0xC
    constexpr uint32_t kHeatKey = 5087;      // record +0x9 (the race's ForceHeatLevel with cops on)
    constexpr uint32_t kGameModeKey = 5090;  // 0 Solo, 1 Split Screen, 2 None
    constexpr uint32_t kTrackingKey = 5097;  // Tracking Mode: 1 (Ranked) locks most rows
    constexpr uint32_t kStoreTable = 0x82B88790;  // the stores, by key / 1000
    constexpr uint32_t kStoreGet = 0x18, kStoreSet = 0x1C;  // their vtable slots

    constexpr uint32_t kScreenSingleton = 0x82C65924;  // FeQuickRaceOptions
    constexpr uint32_t kScreenRaceType = 0x160;        // the store's context: the race type

    // The game's text (language hashes).
    constexpr uint32_t kCopsText = 0x2839A51E;  // "Cops"

    // The On/Off widget: its size (sub_82645330 allocates 0x84 for it) and
    // vtable slots: SetEnabled(bool) +0x24, Disable +0x28, Refresh +4.
    constexpr uint32_t kToggleSize = 0x84;
    constexpr uint32_t kWidgetRefresh = 0x04, kWidgetEnable = 0x24, kWidgetDisable = 0x28;
    constexpr uint32_t kListItemSize = 0x50;

    // FEngHash: EA's string hash on upper case, as sub_823815A0.
    constexpr uint32_t FeHash(const char* s)
    {
        uint32_t h = 0xFFFFFFFFu;
        for (; *s; s++)
        {
            char c = *s;
            if (c >= 'a' && c <= 'z')
                c = char(c - 32);
            h = h * 33u + uint8_t(c);
        }
        return h;
    }
    // The row's list item name (the factory names its rows OPTION_1..9).
    constexpr uint32_t kRowName = FeHash("OPTION_10");

    // The layout's row slots (OPTION_1..OPTION_10).
    constexpr uint32_t kRowSlots = 10;
    // The list (at the screen's +0x28): its items' count at +0x24 (one more
    // than the rows).
    constexpr uint32_t kScreenList = 0x28, kListCount = 0x24;

    // Circuit's rows, as its setup (sub_82644D70) asks the factory
    // (sub_82645330: slot, type; the slot is the type) for them: Game Mode,
    // Tracking Mode, Shadow, Difficulty, Laps, Crew member, Traffic Level,
    // AI Opponents, Catch Up, NOS.
    constexpr uint32_t kCircuit = 1;
    constexpr uint32_t kCircuitRows[] = { 0, 1, 8, 9, 2, 3, 4, 5, 6, 7 };
    constexpr uint32_t kTrackingRow = 1;
    constexpr uint32_t kFactory = 0x82645330;

    // The race types with the row: those with Traffic Level.
    constexpr bool HasCopsRow(uint32_t raceType)
    {
        return raceType == 1 || raceType == 2 || raceType == 7 || raceType == 8 || raceType == 12;
    }

    // Cops stay Off and the row is locked in split screen and in Tracking
    // Mode, as the screen's rules lock Traffic, Crew and the rest there.
    constexpr bool KeepOff(uint32_t gameMode, uint32_t tracking)
    {
        return gameMode == 1 || tracking == 1;
    }
}
