// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon: the pursuit's music and police radio at the moment the player's
// pursuit is over and another driver's isn't (game/carbon/pursuit_sound.h: the
// game reads the one that is gone, and crashed). All of it runs on the game's
// main thread.
//
// Test aids: NFSMW_TEST_NO_CHASER=1 shows these three functions, in any
// pursuit, the moment of the crash (no pursuit of the player's, another one,
// the player standing), and puts the fields back after each; =2 the music's two
// only (#12's crash was there; the radio reads the pursuit first otherwise).
// NFSMW_PURSUIT_GUARD=0 leaves all three as the game has them.
#include <stdafx.h>
#include <game/carbon/pursuit_sound.h>

#include <bit>
#include <cstdlib>

#include <kernel/function.h>
#include <kernel/memory.h>

extern "C" PPC_FUNC(__imp__sub_8256B800);  // a state of the pursuit's music (it)
extern "C" PPC_FUNC(__imp__sub_8256C028);  // another
extern "C" PPC_FUNC(__imp__sub_82561B18);  // a state of the police radio (it)

namespace
{
    namespace pursuit = game::carbon_pursuit;

    int Env(const char* name, int unset)
    {
        const char* v = std::getenv(name);
        return v && v[0] ? std::atoi(v) : unset;
    }

    bool Guard()
    {
        static const bool on = Env("NFSMW_PURSUIT_GUARD", 1) != 0;
        return on;
    }

    // NFSMW_TEST_NO_CHASER, for one call.
    class AsAtTheCrash
    {
    public:
        AsAtTheCrash(uint8_t* base, uint32_t it, bool radio) : base(base), it(it)
        {
            static const int which = Env("NFSMW_TEST_NO_CHASER", 0);
            if (which == 0 || (which == 2 && radio) || !it)
            {
                this->it = 0;
                return;
            }
            for (size_t i = 0; i < std::size(kFields); i++)
            {
                was[i] = PPC_LOAD_U32(it + kFields[i]);
                PPC_STORE_U32(it + kFields[i], kValues[i]);
            }
            static bool s_said = false;
            if (!s_said)
            {
                s_said = true;
                fprintf(stderr, "[pursuit] TEST: the music%s the player's pursuit over, another one going on, and the player standing\n", which == 2 ? " sees" : " and the radio see");
                fflush(stderr);
            }
        }
        ~AsAtTheCrash()
        {
            if (it && PPC_LOAD_U32(pursuit::kPursuit) == it)
                for (size_t i = 0; i < std::size(kFields); i++)
                    PPC_STORE_U32(it + kFields[i], was[i]);
        }

    private:
        static constexpr uint32_t kFields[] = { pursuit::kPlayers, pursuit::kStatus, pursuit::kSpeed };
        static constexpr uint32_t kValues[] = { 0, pursuit::kOthersOnly, 0 };
        uint8_t* base;
        uint32_t it;
        uint32_t was[std::size(kFields)]{};
    };

    void Say(const char* who)
    {
        static bool s_said = false;
        if (s_said)
            return;
        s_said = true;
        fprintf(stderr, "[pursuit] the player's pursuit is over, another driver's isn't: the %s goes on without the player's (the game reads it here)\n", who);
        fflush(stderr);
    }

    void Music(PPCContext& ctx, uint8_t* base, void (*state)(PPCContext&, uint8_t*))
    {
        const uint32_t it = PPC_LOAD_U32(pursuit::kPursuit);
        const AsAtTheCrash test(base, it, false);
        const float slow = std::bit_cast<float>(PPC_LOAD_U32(ctx.r3.u32 + pursuit::kMusicScale)) * std::bit_cast<float>(PPC_LOAD_U32(pursuit::kMusicSlow));
        const uint32_t speed = it ? PPC_LOAD_U32(it + pursuit::kSpeed) : 0;
        if (!Guard() || !it || !pursuit::MusicAsksNobody(it, PPC_LOAD_U32(it + pursuit::kPlayers), PPC_LOAD_U32(it + pursuit::kStatus),
                std::bit_cast<float>(speed), slow))
            return state(ctx, base);

        Say("music");
        const uint32_t enough = std::bit_cast<uint32_t>(slow);
        PPC_STORE_U32(it + pursuit::kSpeed, enough);
        state(ctx, base);
        if (PPC_LOAD_U32(pursuit::kPursuit) == it && PPC_LOAD_U32(it + pursuit::kSpeed) == enough)
            PPC_STORE_U32(it + pursuit::kSpeed, speed);
    }
}

PPC_FUNC(sub_8256B800)
{
    Music(ctx, base, __imp__sub_8256B800);
}

PPC_FUNC(sub_8256C028)
{
    Music(ctx, base, __imp__sub_8256C028);
}

PPC_FUNC(sub_82561B18)
{
    const uint32_t it = PPC_LOAD_U32(pursuit::kPursuit);
    const AsAtTheCrash test(base, it, true);
    if (Guard() && it && pursuit::RadioAsksNobody(it, PPC_LOAD_U32(it + pursuit::kPlayers), PPC_LOAD_U32(it + pursuit::kStatus),
            PPC_LOAD_U32(it + pursuit::kRadio), PPC_LOAD_U32(it + pursuit::kCars) != PPC_LOAD_U32(it + pursuit::kCarsEnd)))
        return Say("radio");
    __imp__sub_82561B18(ctx, base);
}
