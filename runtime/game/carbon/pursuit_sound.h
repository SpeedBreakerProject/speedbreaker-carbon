// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon, the moment the player's pursuit is over while the police still
// chase another driver (GitHub speedbreaker-carbon #12: a crash on stopping in
// a hiding spot after having got away). The hooks are
// game/carbon/pursuit_sound.cpp.
//
// The pursuits' sound (kPursuit) keeps the pursuit of the player (+312) and one
// of somebody else (+316), objects of the game's class AIPursuit: sub_82551248
// looks both up in the list of all pursuits (0x82FFDD20, which the class's
// constructor, sub_821518D8, joins) and tells them apart by whether the chased
// car (+208) is a player's. When the player's is removed, sub_82550898 empties
// +312 and sets the status (+464): 2, the cooldown, or 3 while the other one
// goes on. The next tick (sub_82551540) makes 2 of the 3 as well.
//
// Until then three of the game's functions read the player's pursuit without
// asking whether there is one; only the status 2 keeps them from it:
//   - the pursuit music's states sub_8256B800 (at 8256BA6C) and sub_8256C028
//     (at 8256C1F8, #12's crash: a read at 00000114): once the player drives
//     slower than an eighth of the music's speed scale, they ask its byte +276
//     whether to turn to another state (1). (The same functions check +312 for
//     their other question, a few lines on.)
//   - the police radio's state sub_82561B18: its field +284 (at 82561C84) and
//     four more, as soon as one police car has something to say.
// A pursuit that is over asks for nothing, so the hooks let the music go on as
// at the speed from which it doesn't ask, and the radio wait for the next tick.
//
// tests/carbon_pursuit_sound_test.cpp checks these facts against ppc-carbon/.
#pragma once
#include <cstdint>

namespace game::carbon_pursuit
{
    constexpr uint32_t kPursuit = 0x82FF3200;  // the pointer to the pursuits' sound; 0 without it
    // Its fields.
    constexpr uint32_t kCars = 80, kCarsEnd = 84;  // the police cars (8 bytes each)
    constexpr uint32_t kRadio = 212;               // who speaks on the radio; 0: nobody
    constexpr uint32_t kSpeed = 260;               // the player's speed, mph (float)
    constexpr uint32_t kPlayers = 312;             // the player's pursuit; 0: none
    constexpr uint32_t kStatus = 464;
    constexpr uint32_t kSearching = 1, kCooldown = 2, kOthersOnly = 3;
    // The music's speed scale (float, of the music object) and the share of it
    // below which it asks the pursuit (the game's own constant, 0.125).
    constexpr uint32_t kMusicScale = 64;
    constexpr uint32_t kMusicSlow = 0x8205E854;

    // The music would read a pursuit that isn't there (both of its states; the
    // comparison is the game's: below, and false for a NaN).
    constexpr bool MusicAsksNobody(uint32_t pursuit, uint32_t players, uint32_t status, float speed, float slow)
    {
        return pursuit != 0 && players == 0 && status != kCooldown && speed < slow;
    }

    // The radio would (its states 1 and 2, no speaker and no cars each leave
    // the function before the first read).
    constexpr bool RadioAsksNobody(uint32_t pursuit, uint32_t players, uint32_t status, uint32_t radio, bool cars)
    {
        return pursuit != 0 && players == 0 && status != kSearching && status != kCooldown && radio != 0 && cars;
    }
}
