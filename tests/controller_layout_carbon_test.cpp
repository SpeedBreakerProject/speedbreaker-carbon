// Tests for game/carbon/controller_layout.h and game/controller_hash.h (NFS: Carbon's Settings > Controls >
// Controller, Most Wanted's GitHub #27): the game's attrib keys, the inputs and actions Carbon's data has, a layout's
// rules (one input per action, assigning swaps, defaults, normalizing a file's or the environment's layout), and the
// [controller] options in user/settings.cpp built as Carbon's (keys, defaults, the round trip through settings.toml,
// Reset). Most Wanted's tests/controller_layout_test.cpp, with Carbon's tables (from the game's own data).
#include <game/carbon/controller_layout.h>
#include <user/settings.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { g_failures++; printf("  FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while (0)

using namespace game::controller;

static Layout With(std::initializer_list<std::pair<Action, Input>> changes)
{
    Layout l = DefaultLayout();
    for (auto [a, i] : changes)
        l[size_t(a)] = i;
    return l;
}

int main(int argc, char** argv)
{
    // The hashes: Carbon's data names its actions, inputs and collections by lookup2 (the dump's records: each input's
    // key is lookup2 of its name; the action keys the builder's lookups asked for; the collections the game's table
    // at 0x82063840 holds and the controls picture names, 0x8207DCE8).
    static_assert(hash::Key32("GAMEACTION_GAS") == 0x06525329 && hash::Key32("GAMEACTION_NOS") == 0xABC46A0F);
    CHECK(hash::Key32("GAMEACTION_BRAKE") == 0x82A9B7D8 && hash::Key32("GAMEACTION_HANDBRAKE") == 0x1AAF2C13 &&
        hash::Key32("GAMEACTION_GAMEBREAKER") == 0x98D605B8 && hash::Key32("CAMERAACTION_LOOKBACK") == 0x8DC18FAF &&
        hash::Key32("CAMERAACTION_CHANGE") == 0x2F478795 && hash::Key32("GAMEACTION_SHIFTUP") == 0x06DBD3C3 &&
        hash::Key32("GAMEACTION_SHIFTDOWN") == 0x50638735 && hash::Key32("GAMEACTION_RESET") == 0xB488445A &&
        hash::Key32("GAMEACTION_CREWDEFENSIVE") == 0x434446BE && hash::Key32("HUDACTION_ENGAGE_EVENT") == 0xBBAB56EF &&
        hash::Key32("HUDACTION_PAD_LEFT") == 0xE2D51BDC && hash::Key32("HUDACTION_PAD_RIGHT") == 0x713C8F5C &&
        hash::Key32("HUDACTION_PAD_DOWN") == 0x112B5D2D, "the actions' keys in the dump");
    CHECK(hash::Key32("controller") == 0x2DEE1998, "the class: %08X", hash::Key32("controller"));
    CHECK(hash::Key32("drive_analog") == 0xAD37E45A && hash::Key32("drive") == 0x73928352 && hash::Key32("drive7_analog") == 0xD4C4AF73 &&
        hash::Key32("mswheel") == 0x18F9A0EF && hash::Key32("hud") == 0x26190AC6 && hash::Key32("hud_analog") == 0xCAAE372F,
        "the collections");
    // The device's inputs as the dump read them (key: lookup2 of the name).
    struct { const char* name; uint32_t key; } inputs[] = {
        { "A", 0x48FC13CF }, { "B", 0xB2ED475C }, { "X", 0xE1338132 }, { "Y", 0x4D917D0F }, { "Black", 0xB2AE322C },
        { "White", 0x30BF88B3 }, { "L", 0xE9195336 }, { "R", 0xB62B540F }, { "LThumb", 0x30BEE2D4 }, { "RThumb", 0xAFA0BD9E },
        { "ARY_U", 0x7C1D0B82 }, { "ARY_D", 0x41A218C3 }, { "ARX_L", 0xCB0F4522 }, { "ARX_R", 0xBF15C40F }, { "DUp", 0x5AC3F396 },
        { "DDown", 0x3FB3C47C }, { "DLeft", 0x3859BBB1 }, { "DRight", 0x574BE632 }, { "Back", 0x08C1B735 },
    };
    for (const auto& in : inputs)
        CHECK(hash::Key32(in.name) == in.key, "%s: %08X", in.name, hash::Key32(in.name));
    // Every input of the table is one of the device's (its records' names).
    for (const InputInfo& in : kInputTable)
    {
        bool found = false;
        for (const auto& d : inputs)
            found |= std::string(d.name) == in.attrib;
        CHECK(found, "%s: a device input", in.attrib);
    }

    // The inputs: in order, each named in the game's records once, with a token and a label of its own; buttons
    // have one XInput bit, triggers and stick directions none.
    std::set<std::string> tokens, labels, attribs;
    for (size_t i = 0; i < kInputs; i++)
    {
        const InputInfo& in = kInputTable[i];
        CHECK(size_t(in.input) == i, "input %zu in order", i);
        CHECK(tokens.insert(in.token).second && labels.insert(in.label).second && attribs.insert(in.attrib).second, "input %zu unique", i);
        if (in.kind == Kind::Button)
            CHECK(in.button && (in.button & (in.button - 1)) == 0, "%s: one bit", in.token);
        else
            CHECK(in.button == 0, "%s: no bit", in.token);
    }
    CHECK(kInputs == 19, "%zu inputs", kInputs);
    for (const char* never : { "start", "ls_left", "ls_right", "ls_up", "ls_down" })
        CHECK(!tokens.count(never), "%s is not offered (Start pauses, the left stick steers)", never);

    // The actions: drive_analog's and the HUD's bindings (the game's data: dump-bindings.txt, AD37E45A and 26190AC6).
    const Layout def = DefaultLayout();
    CHECK(Valid(def), "the default is a layout");
    CHECK(kActions == 15, "%zu actions", kActions);
    CHECK(def[size_t(Action::Gas)] == Input::RT && def[size_t(Action::Brake)] == Input::LT && def[size_t(Action::Ebrake)] == Input::A &&
        def[size_t(Action::Nitrous)] == Input::B && def[size_t(Action::Speedbreaker)] == Input::X &&
        def[size_t(Action::ShiftUp)] == Input::RightStickUp && def[size_t(Action::ShiftDown)] == Input::RightStickDown &&
        def[size_t(Action::Camera)] == Input::RB && def[size_t(Action::LookBack)] == Input::LB && def[size_t(Action::Crew)] == Input::Y &&
        def[size_t(Action::Reset)] == Input::Back && def[size_t(Action::Engage)] == Input::DpadUp &&
        def[size_t(Action::PadLeft)] == Input::DpadLeft && def[size_t(Action::PadRight)] == Input::DpadRight &&
        def[size_t(Action::PadDown)] == Input::DpadDown, "drive_analog and hud");
    std::set<std::string> actionAttribs;
    for (const ActionInfo& a : kActionTable)
    {
        CHECK(a.hud == (std::string(a.attrib).rfind("HUDACTION_", 0) == 0), "%s: HUD or not by its name", a.attrib);
        CHECK(actionAttribs.insert(a.attrib).second, "%s: one row each (Carbon has Look Back on one button)", a.attrib);
        CHECK(a.f16 == 0.0f, "%s: the data's f16", a.attrib);
    }
    CHECK(Info(Action::Gas).flag == 0 && Info(Action::Brake).flag == 0 && Info(Action::Ebrake).flag == 0 && Info(Action::Nitrous).flag == 0 &&
        Info(Action::LookBack).flag == 0 && Info(Action::Speedbreaker).flag == 1 && Info(Action::Crew).flag == 1 &&
        Info(Action::Camera).flag == 1 && Info(Action::Camera).deadzone == 0.3f && Info(Action::LookBack).deadzone == 0.0f &&
        Info(Action::Reset).flag == 1 && Info(Action::Engage).flag == 1, "the data's flags and deadzones");
    // Gas and Brake on a stick: the deadzone drive5_analog has (0.46); a press-action keeps its own.
    CHECK(RecordDeadzone(Info(Action::Gas), Input::RightStickUp) == 0.46f && RecordDeadzone(Info(Action::Gas), Input::RT) == 0.0f &&
        RecordDeadzone(Info(Action::Gas), Input::A) == 0.0f && RecordDeadzone(Info(Action::ShiftUp), Input::RightStickUp) == 0.0f &&
        RecordDeadzone(Info(Action::LookBack), Input::RightStickDown) == 0.46f, "deadzones");

    // Conflicts and swaps: assigning a used input swaps the two actions; a free one moves the action; the same one
    // changes nothing; nothing is ever unbound or doubled.
    {
        // GitHub #27's example: Speedbreaker on B, Nitrous on X.
        Layout l = Assign(def, Action::Speedbreaker, Input::B);
        CHECK(l[size_t(Action::Speedbreaker)] == Input::B && l[size_t(Action::Nitrous)] == Input::X && Valid(l), "#27: swapped");
        CHECK(Assign(def, Action::Nitrous, Input::X) == l, "the same layout from the other row");
        CHECK(!IsDefault(l) && IsDefault(Assign(l, Action::Nitrous, Input::B)), "and back");
        Layout m = Assign(def, Action::Speedbreaker, Input::RightStickClick);  // free
        CHECK(m[size_t(Action::Speedbreaker)] == Input::RightStickClick && ActionOn(m, Input::X) == Action::Count && Valid(m), "free input");
        CHECK(Assign(def, Action::Gas, Input::RT) == def, "its own input");
        Layout n = Assign(def, Action::Gas, Input::A);  // gas on a button, e-brake on the trigger
        CHECK(n[size_t(Action::Gas)] == Input::A && n[size_t(Action::Ebrake)] == Input::RT && Valid(n), "gas on A");
        Layout h = Assign(def, Action::Nitrous, Input::DpadUp);  // a driving action on the HUD's D-pad: the HUD action moves
        CHECK(h[size_t(Action::Engage)] == Input::B && Valid(h), "HUD and driving share one layout");
        Layout c = Assign(def, Action::Crew, Input::LB);  // the crew's order on LB, Look Back on Y
        CHECK(c[size_t(Action::Crew)] == Input::LB && c[size_t(Action::LookBack)] == Input::Y && Valid(c), "crew and look back");
        // Every assignment from every layout reached so far stays valid.
        Layout walk = def;
        for (size_t step = 0; step < 400; step++)
        {
            walk = Assign(walk, Action((step * 7) % kActions), Input((step * 11) % kInputs));
            if (!Valid(walk))
            {
                CHECK(false, "step %zu", step);
                break;
            }
        }
    }

    // Reset: the default layout, which means the game's own controls.
    CHECK(IsDefault(DefaultLayout()), "reset");

    // Normalize: a valid layout as it is; a doubled input keeps the first action (page order), the second takes its
    // default if free, else the first free input; out-of-range values the same.
    {
        Layout dup = With({ { Action::Nitrous, Input::X } });  // Speedbreaker's X too
        Layout n = Normalize(dup);
        CHECK(Valid(n) && n[size_t(Action::Nitrous)] == Input::X, "the first keeps X");
        CHECK(n[size_t(Action::Speedbreaker)] == Input::B, "Speedbreaker takes the free default... %s", Info(n[size_t(Action::Speedbreaker)]).token);
        Layout both = With({ { Action::Nitrous, Input::X }, { Action::Ebrake, Input::B } });
        Layout m = Normalize(both);
        CHECK(Valid(m) && m[size_t(Action::Ebrake)] == Input::B && m[size_t(Action::Nitrous)] == Input::X, "earlier rows keep theirs");
        CHECK(m[size_t(Action::Speedbreaker)] == Input::A, "Speedbreaker: its X taken, its default taken, the first free one (A, E-Brake's old)");
        Layout bad = def;
        bad[size_t(Action::Camera)] = Input(200);
        CHECK(Normalize(bad) == def, "out of range: its default");
        CHECK(Normalize(def) == def && Normalize(With({ { Action::Speedbreaker, Input::B }, { Action::Nitrous, Input::X } })) ==
            With({ { Action::Speedbreaker, Input::B }, { Action::Nitrous, Input::X } }), "valid ones unchanged");
    }

    // The options: one per action, in order, the [controller] table, the default input, hidden (the page draws them),
    // live, an environment variable each; every input a value of each, saved by its token.
    for (size_t i = 0; i < kActions; i++)
    {
        const settings::Option& o = settings::Info(kActionTable[i].id);
        CHECK(o.table == std::string("controller") && o.category == settings::Category::Controls && o.type == settings::Type::Enum &&
            o.hidden && o.apply == settings::Apply::Live && o.env && o.entries.size() == kInputs, "%s", o.key);
        CHECK(o.defaultValue == double(int32_t(kActionTable[i].defaultInput)), "%s: default", o.key);
        for (size_t k = 0; k < kInputs; k++)
            CHECK(o.entries[k].value == int32_t(k) && o.entries[k].token == std::string(kInputTable[k].token), "%s entry %zu", o.key, k);
    }
    // The rows' names: Carbon's own, as its Options > Controls shows them, and the two
    // rows Carbon alone has.
    {
        const char* names[kActions] = { "Accelerate", "Brake/Reverse", "Handbrake", "Nitrous", "Speedbreaker", "Shift Up",
            "Shift Down", "Change View", "Look Back", "Activate Crew Member", "Reset Car", "Enter Shop / Engage Event",
            "World Map", "SMS", "Unused (D-pad Down)" };
        for (size_t i = 0; i < kActions; i++)
            CHECK(settings::Info(kActionTable[i].id).label == std::string(names[i]), "row %zu: %s", i, settings::Info(kActionTable[i].id).label);
    }
    CHECK(settings::Find("controller", "nitrous") == &settings::Info(settings::Id::PadNitrous) &&
        settings::Find("controller", "crew") == &settings::Info(settings::Id::PadCrew), "keys");

    // The round trip: #27's layout set, saved, loaded back; Reset puts the defaults back; a hand edit that doubles an
    // input loads normalized.
    {
        const std::filesystem::path dir = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::temp_directory_path() / "controller_layout_carbon_test";
        std::filesystem::create_directories(dir);
        const std::filesystem::path file = dir / "settings.toml";
        settings::Load(file);
        CHECK(IsDefault(StoredLayout()) && IsDefault(EffectiveLayout()), "no file: the default");
        const Layout want = Assign(def, Action::Speedbreaker, Input::B);
        for (size_t i = 0; i < kActions; i++)
            settings::Set(kActionTable[i].id, double(int32_t(want[i])));
        CHECK(StoredLayout() == want && EffectiveLayout() == want, "set");
        CHECK(settings::Save(file), "saved");
        std::stringstream text;
        {
            std::ifstream in(file);
            text << in.rdbuf();
        }  // closed first: Windows refuses to remove a file that is still open
        CHECK(text.str().find("[controller]") != std::string::npos && text.str().find("speedbreaker = \"b\"") != std::string::npos &&
            text.str().find("nitrous = \"x\"") != std::string::npos, "the file: %s", text.str().substr(text.str().find("[controller]")).substr(0, 200).c_str());
        for (size_t i = 0; i < kActions; i++)
            settings::Reset(kActionTable[i].id);
        CHECK(IsDefault(StoredLayout()), "reset");
        settings::Load(file);
        CHECK(StoredLayout() == want, "loaded back");
        // A hand edit: X twice.
        std::string edited = text.str();
        const size_t at = edited.find("nitrous = \"x\"");
        edited.replace(at, std::string("nitrous = \"x\"").size(), "nitrous = \"b\"");
        const size_t at2 = edited.find("speedbreaker = \"b\"");
        edited.replace(at2, std::string("speedbreaker = \"b\"").size(), "speedbreaker = \"x\"");
        const size_t at3 = edited.find("ebrake = \"a\"");
        edited.replace(at3, std::string("ebrake = \"a\"").size(), "ebrake = \"x\"");
        std::ofstream(file) << edited;
        settings::Load(file);
        const Layout got = StoredLayout();
        CHECK(Valid(got) && got[size_t(Action::Ebrake)] == Input::X && got[size_t(Action::Nitrous)] == Input::B &&
            got[size_t(Action::Speedbreaker)] == Input::A, "a doubled X loads as a layout (Handbrake keeps it, Speedbreaker gets A)");
        std::error_code removed;
        std::filesystem::remove(file, removed);  // the test's own scratch file
        CHECK(!removed, "the scratch file removed: %s", removed.message().c_str());
    }

    if (g_failures)
    {
        printf("controller_layout_carbon_test: %d failures\n", g_failures);
        return 1;
    }
    printf("controller_layout_carbon_test: all passed\n");
    return 0;
}
