// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// NFS: Carbon's Settings > Controls > Controller (Most Wanted's
// game/controller_layout.h, GitHub #27, with Carbon's own actions): which
// pad input each of the game's driving actions is on. Header only and
// SDL-free: game/carbon/controller_remap.cpp gives the game these bindings,
// ui/settings_menu.cpp draws one row per action, and
// tests/controller_layout_carbon_test.cpp checks the rules.
//
// A layout has one input per action and no input twice, so nothing is left
// unbound: assigning an input that another action has swaps the two. The
// default is the game's own default control type (Options > Controls:
// "drive_analog", configuration 1 with stick steering), and a layout equal
// to it changes nothing at all: the game builds its own bindings, for
// whichever control type the player chose. A layout that differs replaces
// every control type's driving actions (steering stays on the left stick)
// and the HUD's D-pad actions; the menus keep their own bindings (A, B, ...),
// which are other attrib data.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

#include <game/controller_hash.h>
#include <user/settings.h>

namespace game::controller
{
    // The inputs an action can be put on (Start pauses, and the left stick
    // steers: neither is offered). Page order.
    enum class Input : uint8_t
    {
        A, B, X, Y, LB, RB, LT, RT,
        LeftStickClick, RightStickClick,
        RightStickUp, RightStickDown, RightStickLeft, RightStickRight,
        DpadUp, DpadDown, DpadLeft, DpadRight,
        Back,
        Count
    };
    constexpr size_t kInputs = size_t(Input::Count);

    enum class Kind : uint8_t { Button, Trigger, StickDirection };

    struct InputInfo
    {
        Input input;
        const char* token;      // settings.toml
        const char* label;      // the page
        const char* attrib;     // its name in the game's controller records (the device's input table)
        Kind kind;
        uint16_t button;        // XInput's bit (0: a trigger or a stick direction)
    };

    // XInput's bits (hid/key_map.h's, as literals).
    namespace bit
    {
        constexpr uint16_t DpadUp = 0x0001, DpadDown = 0x0002, DpadLeft = 0x0004, DpadRight = 0x0008;
        constexpr uint16_t Start = 0x0010, Back = 0x0020, LeftThumb = 0x0040, RightThumb = 0x0080;
        constexpr uint16_t LB = 0x0100, RB = 0x0200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000;
    }

    constexpr InputInfo kInputTable[kInputs] = {
        { Input::A, "a", "A", "A", Kind::Button, bit::A },
        { Input::B, "b", "B", "B", Kind::Button, bit::B },
        { Input::X, "x", "X", "X", Kind::Button, bit::X },
        { Input::Y, "y", "Y", "Y", Kind::Button, bit::Y },
        { Input::LB, "lb", "LB", "Black", Kind::Button, bit::LB },
        { Input::RB, "rb", "RB", "White", Kind::Button, bit::RB },
        { Input::LT, "lt", "LT", "L", Kind::Trigger, 0 },
        { Input::RT, "rt", "RT", "R", Kind::Trigger, 0 },
        { Input::LeftStickClick, "ls_click", "Left Stick Click", "LThumb", Kind::Button, bit::LeftThumb },
        { Input::RightStickClick, "rs_click", "Right Stick Click", "RThumb", Kind::Button, bit::RightThumb },
        { Input::RightStickUp, "rs_up", "Right Stick Up", "ARY_U", Kind::StickDirection, 0 },
        { Input::RightStickDown, "rs_down", "Right Stick Down", "ARY_D", Kind::StickDirection, 0 },
        { Input::RightStickLeft, "rs_left", "Right Stick Left", "ARX_L", Kind::StickDirection, 0 },
        { Input::RightStickRight, "rs_right", "Right Stick Right", "ARX_R", Kind::StickDirection, 0 },
        { Input::DpadUp, "dpad_up", "D-pad Up", "DUp", Kind::Button, bit::DpadUp },
        { Input::DpadDown, "dpad_down", "D-pad Down", "DDown", Kind::Button, bit::DpadDown },
        { Input::DpadLeft, "dpad_left", "D-pad Left", "DLeft", Kind::Button, bit::DpadLeft },
        { Input::DpadRight, "dpad_right", "D-pad Right", "DRight", Kind::Button, bit::DpadRight },
        { Input::Back, "back", "Back", "Back", Kind::Button, bit::Back },
    };

    constexpr const InputInfo& Info(Input i) { return kInputTable[size_t(i)]; }

    consteval bool InputsInOrder()
    {
        for (size_t i = 0; i < kInputs; i++)
            if (size_t(kInputTable[i].input) != i)
                return false;
        return true;
    }
    static_assert(InputsInOrder(), "one InputInfo per Input, in Input order");

    // The actions a row puts on an input: every action the game's control
    // types bind on a controller, but steering (the left stick), and the HUD
    // map's D-pad ones (as the game's own data binds them on a controller).
    // Not offered: the HUD's Pause (Start), Skip Cutscene (A, in
    // cutscenes only, beside Handbrake by the game's own design), Next Song
    // (Left Stick Click) and voice chat (Right Stick Click), which stay as
    // the game has them; the clutch, which every control type binds to a
    // wheel's clutch pedal alone (W_CLUTCH: no controller input); and the
    // gear-by-gear shifts, the other crew orders, oversteer and the debug
    // actions, which no control type binds. Unlike Most Wanted's, Carbon's
    // drive_analog has Look Back on one button (LB), and Y is the crew's
    // order (GAMEACTION_CREWDEFENSIVE). Page order.
    enum class Action : uint8_t
    {
        Gas, Brake, Ebrake, Nitrous, Speedbreaker, ShiftUp, ShiftDown, Camera, LookBack, Crew, Reset,
        Engage, PadLeft, PadRight, PadDown,
        Count
    };
    constexpr size_t kActions = size_t(Action::Count);

    // What the game's own drive_analog (configuration 1, stick steering) and
    // "hud" have for each (dump-bindings.txt; every record's f16 is 0).
    struct ActionInfo
    {
        Action action;
        settings::Id id;        // its option ([controller] table)
        const char* attrib;     // the game's action name (its key: hash::Key32)
        Input defaultInput;
        bool hud;               // the HUD map's (HUDACTION_*), not the control type's
        uint32_t flag;          // the record's flag: how the game reads the input (0 a value, 1 a press)
        float deadzone;         // the record's +12
        float f16;              // the record's +16
    };

    constexpr ActionInfo kActionTable[kActions] = {
        { Action::Gas, settings::Id::PadGas, "GAMEACTION_GAS", Input::RT, false, 0, 0.0f, 0.0f },
        { Action::Brake, settings::Id::PadBrake, "GAMEACTION_BRAKE", Input::LT, false, 0, 0.0f, 0.0f },
        { Action::Ebrake, settings::Id::PadEbrake, "GAMEACTION_HANDBRAKE", Input::A, false, 0, 0.0f, 0.0f },
        { Action::Nitrous, settings::Id::PadNitrous, "GAMEACTION_NOS", Input::B, false, 0, 0.0f, 0.0f },
        { Action::Speedbreaker, settings::Id::PadSpeedbreaker, "GAMEACTION_GAMEBREAKER", Input::X, false, 1, 0.0f, 0.0f },
        { Action::ShiftUp, settings::Id::PadShiftUp, "GAMEACTION_SHIFTUP", Input::RightStickUp, false, 1, 0.0f, 0.0f },
        { Action::ShiftDown, settings::Id::PadShiftDown, "GAMEACTION_SHIFTDOWN", Input::RightStickDown, false, 1, 0.0f, 0.0f },
        { Action::Camera, settings::Id::PadCamera, "CAMERAACTION_CHANGE", Input::RB, false, 1, 0.3f, 0.0f },
        { Action::LookBack, settings::Id::PadLookBack, "CAMERAACTION_LOOKBACK", Input::LB, false, 0, 0.0f, 0.0f },
        { Action::Crew, settings::Id::PadCrew, "GAMEACTION_CREWDEFENSIVE", Input::Y, false, 1, 0.0f, 0.0f },
        { Action::Reset, settings::Id::PadReset, "GAMEACTION_RESET", Input::Back, false, 1, 0.0f, 0.0f },
        { Action::Engage, settings::Id::PadEngage, "HUDACTION_ENGAGE_EVENT", Input::DpadUp, true, 1, 0.0f, 0.0f },
        { Action::PadLeft, settings::Id::PadPadLeft, "HUDACTION_PAD_LEFT", Input::DpadLeft, true, 1, 0.0f, 0.0f },
        { Action::PadRight, settings::Id::PadPadRight, "HUDACTION_PAD_RIGHT", Input::DpadRight, true, 1, 0.0f, 0.0f },
        { Action::PadDown, settings::Id::PadPadDown, "HUDACTION_PAD_DOWN", Input::DpadDown, true, 1, 0.0f, 0.0f },
    };

    // An action's record on an input: its flag, and its deadzone, but a value
    // (flag 0) on a stick direction past 0.46, as Most Wanted's
    // configuration 5 has Gas and Brake on the right stick.
    constexpr float RecordDeadzone(const ActionInfo& a, Input i)
    {
        if (a.flag == 0 && kInputTable[size_t(i)].kind == Kind::StickDirection)
            return a.deadzone > 0.46f ? a.deadzone : 0.46f;
        return a.deadzone;
    }

    constexpr const ActionInfo& Info(Action a) { return kActionTable[size_t(a)]; }

    consteval bool ActionsInOrder()
    {
        for (size_t i = 0; i < kActions; i++)
            if (size_t(kActionTable[i].action) != i || size_t(kActionTable[i].id) != size_t(settings::Id::PadGas) + i)
                return false;
        return true;
    }
    static_assert(ActionsInOrder(), "one ActionInfo per Action, in Action order, over the Pad options in order");

    // One input per action.
    using Layout = std::array<Input, kActions>;

    constexpr Layout DefaultLayout()
    {
        Layout l{};
        for (size_t i = 0; i < kActions; i++)
            l[i] = kActionTable[i].defaultInput;
        return l;
    }

    constexpr bool IsDefault(const Layout& l) { return l == DefaultLayout(); }

    // No input twice, every one of them an input.
    constexpr bool Valid(const Layout& l)
    {
        bool used[kInputs] = {};
        for (Input i : l)
        {
            if (size_t(i) >= kInputs || used[size_t(i)])
                return false;
            used[size_t(i)] = true;
        }
        return true;
    }

    // The action on an input; Action::Count: none.
    constexpr Action ActionOn(const Layout& l, Input input)
    {
        for (size_t i = 0; i < kActions; i++)
            if (l[i] == input)
                return Action(i);
        return Action::Count;
    }

    // `action` on `input`; the action that had it (if another) takes
    // `action`'s old input: the two swap, so nothing is left unbound.
    constexpr Layout Assign(Layout l, Action action, Input input)
    {
        const Action other = ActionOn(l, input);
        if (other != Action::Count && other != action)
            l[size_t(other)] = l[size_t(action)];
        l[size_t(action)] = input;
        return l;
    }

    // A layout from the file or the environment as it is if valid; else
    // each action past the first on an input (in page order), or on no
    // input, takes its default if that is free, else the first free input.
    constexpr Layout Normalize(Layout l)
    {
        if (Valid(l))
            return l;
        bool used[kInputs] = {};
        bool redo[kActions] = {};
        for (size_t i = 0; i < kActions; i++)
        {
            const size_t in = size_t(l[i]);
            if (in >= kInputs || used[in])
                redo[i] = true;
            else
                used[in] = true;
        }
        for (size_t i = 0; i < kActions; i++)
        {
            if (!redo[i])
                continue;
            size_t pick = size_t(kActionTable[i].defaultInput);
            if (used[pick])
                for (pick = 0; pick < kInputs && used[pick]; pick++) {}
            l[i] = Input(pick);
            used[pick] = true;
        }
        return l;
    }

    // The layout in settings: stored (what the page shows and edits) or in
    // effect this run (an environment variable wins), normalized.
    inline Layout StoredLayout()
    {
        Layout l{};
        for (size_t i = 0; i < kActions; i++)
            l[i] = Input(int(settings::GetStoredValue(kActionTable[i].id)));
        return Normalize(l);
    }

    inline Layout EffectiveLayout()
    {
        Layout l{};
        for (size_t i = 0; i < kActions; i++)
            l[i] = Input(settings::GetInt(kActionTable[i].id));
        return Normalize(l);
    }
}
