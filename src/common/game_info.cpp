#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <string>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "common/aspect.h"
#include "common/controllers.h"
#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "common/menu.h"
#include "common/menu_cursor.h"
#include "common/options.h"
#include "common/picture.h"
#include "common/post_fx.h"
#include "common/prompts.h"
#include "common/sheet_pictures.h"

namespace game {

namespace {

constexpr intptr_t kKeyWasDown = 1 << 30;  // WM_KEYDOWN lParam: a held key's repeat

// the settings panel's keys, the raw mouse and the cursor; F3 stays with the host
bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (lp & kKeyWasDown) break;
            if (PanelKey(int(wp)) || (wp == VK_ESCAPE && app::MenuOpen() && !app::Capturing())) {
                app::ToggleMenu();
                *result = 0;
                return true;
            }
            break;
        case WM_SYSCOMMAND:
            // F10 and a bound Alt must not open the window menu
            if ((wp & 0xFFF0) == SC_KEYMENU) {
                *result = 0;
                return true;
            }
            break;
        case WM_INPUT:
            OnRawInput(hwnd, lp);
            break;  // DefWindowProc still frees the input
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ClipCursor(nullptr);
            if (LOWORD(wp) == WA_CLICKACTIVE) WindowClicked();
            break;
        case WM_KILLFOCUS:
            ClipCursor(nullptr);
            break;
        case WM_SETCURSOR:
            // the panel has the arrow (ImGui sets it), the game's menus theirs, play with the mouse aiming none
            if (LOWORD(lp) != HTCLIENT || app::MenuOpen()) break;
            if (!SetMenuCursor()) {
                if (!Opt().mouse_look) break;
                SetCursor(nullptr);
            }
            *result = TRUE;
            return true;
    }
    return false;
}

// Back held and Start pressed on a controller opens or closes the panel; neither button reaches the game until both
// are let go
constexpr uint16_t kStart = 0x10, kBack = 0x20;
std::atomic<bool> g_combo[4];

void PanelCombo(int port, input::Pad& pad) {
    if (port < 0 || port >= 4) return;
    bool start = pad.buttons & kStart, back = pad.buttons & kBack;
    if (g_combo[port]) {
        if (start || back) pad.buttons &= uint16_t(~(kStart | kBack));
        else g_combo[port] = false;
        return;
    }
    if (!start || !back || !Opt().pad_panel_combo) return;
    app::ToggleMenu();
    g_combo[port] = true;
    pad.buttons &= uint16_t(~(kStart | kBack));
}

// the controllers there are and one in use, for the button prompts
void NoteUse(int port, const input::Pad& pad) {
    constexpr int kStick = 12000, kPressed = 0x40;  // past a worn stick's rest, and an analog button's
    static std::atomic<uint32_t> connected{0};
    if (port < 0 || port >= 4) return;
    if (pad.connected) connected |= 1u << port;
    else connected &= ~(1u << port);
    NoteControllers(connected != 0);
    if (!pad.connected) return;
    bool used = pad.buttons != 0;
    for (uint8_t a : pad.analog) used |= a > kPressed;
    for (int16_t axis : {pad.lx, pad.ly, pad.rx, pad.ry}) used |= std::abs(int(axis)) > kStick;
    if (used) {
        NoteController();
        MenuKeysUsed();
    }
}

// the game sees no input while the panel is open; the keyboard is always there, so it never asks for a controller
void Pad(int port, input::Pad& pad) {
    if (PollsController()) return NoteUse(port, pad);
    bool panel = app::MenuOpen() || app::Capturing();
    bool keyboard = TakePort(port, pad, !panel);
    if (port == 0) UpdateMenuCursor();
    PanelCombo(port, pad);
    if (panel || app::MenuOpen()) {
        pad = input::Pad{.connected = pad.connected || keyboard};
    } else {
        SettlePad(port, pad);
        if (keyboard) {
            input::Pad keys = Keyboard(port);
            TakeKeys(port, keys);
            MergePad(pad, keys);
        }
    }
    NoteDirections(port, pad);
}

// the game's own settings screen has pictures of its own, the buttons those of the keys
uint64_t StandIn(uint64_t key, uint32_t width, uint32_t height) {
    uint64_t name = SheetPicture(key);
    return name ? name : PromptPicture(key, width, height);
}

bool DrawStandIn(uint64_t name, uint32_t& width, uint32_t& height, std::vector<uint32_t>& bgra) {
    return DrawSheet(name, width, height, bgra) || DrawPrompt(name, width, height, bgra);
}

void Init() {
    LoadBindings();
    StartPostFx();
    script::Start();
}

// a choice kept in the settings file by its name
template <size_t N>
void LoadChoice(const toml::table& t, const char* key, const char* const (&names)[N], uint32_t& index) {
    if (auto name = t[key].value<std::string>())
        for (uint32_t i = 0; i < N; i++)
            if (*name == names[i]) index = i;
}
template <size_t N>
void SaveChoice(toml::table& t, const char* key, const char* const (&names)[N], uint32_t index) {
    t.insert_or_assign(key, std::string(names[index < N ? index : 0]));
}

// the keyboard's bindings and the choices kept by name, which the options list cannot hold
void Load(const void* table) {
    const toml::table& t = *static_cast<const toml::table*>(table);
    if (auto name = t["aspect_ratio"].value<std::string>())
        for (uint32_t i = 0; i < kAspectCount; i++)
            if (*name == kAspects[i].name) Opt().aspect = i;
    LoadChoice(t, "anti_aliasing", kAntiAliasing, Opt().anti_aliasing);
    LoadChoice(t, "ambient_occlusion", kAmbientOcclusion, Opt().ambient_occlusion);
    LoadChoice(t, "colorblind_mode", kColorblindModes, Opt().colorblind_mode);
    LoadChoice(t, "button_prompts", kButtonPrompts, Opt().button_prompts);
    if (const toml::table* keys = t["keys"].as_table())
        for (auto&& [id, value] : *keys)
            if (auto v = value.value<std::string>()) Opt().keys[std::string(id.str())] = *v;
}

void Save(void* table) {
    toml::table& t = *static_cast<toml::table*>(table);
    t.insert_or_assign("aspect_ratio", std::string(kAspects[Opt().aspect < kAspectCount ? Opt().aspect : 0].name));
    SaveChoice(t, "anti_aliasing", kAntiAliasing, Opt().anti_aliasing);
    SaveChoice(t, "ambient_occlusion", kAmbientOcclusion, Opt().ambient_occlusion);
    SaveChoice(t, "colorblind_mode", kColorblindModes, Opt().colorblind_mode);
    SaveChoice(t, "button_prompts", kButtonPrompts, Opt().button_prompts);
    toml::table keys;
    for (const auto& [id, value] : Opt().keys) keys.insert(id, value);
    t.insert("keys", keys);
}

}  // namespace

Options& Opt() {
    static Options o;
    return o;
}

}  // namespace game

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"Medal of Honor: Frontline - XBE Recomp", // window and splash
    .short_title = L"MOH Frontline",      // message boxes
    .name = L"MOHFL",                     // window classes, crash dumps, handover event
    .log = "mohfl",                       // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "MOHFL"}}, // each recompiled xbe and its exe, for title launches
    .options = {{"mouse_look", &game::Opt().mouse_look, nullptr},  // game settings kept in the settings file
                {"mouse_sensitivity", nullptr, &game::Opt().mouse_sensitivity},
                {"invert_mouse", &game::Opt().invert_mouse, nullptr},
                {"mouse_in_menus", &game::Opt().menu_mouse, nullptr},
                {"pad_panel_combo", &game::Opt().pad_panel_combo, nullptr},
                {"garand_early_reload", &game::Opt().garand_reload, nullptr},
                {"quick_tap_fire", &game::Opt().quick_tap_fire, nullptr},
                {"aim_down_sights", &game::Opt().aim_down_sights, nullptr},
                {"walk_while_aiming", &game::Opt().walk_while_aiming, nullptr},
                {"field_of_view", nullptr, &game::Opt().field_of_view},
                {"double_draw_distance", &game::Opt().double_distance, nullptr},
                {"fps_counter", &game::Opt().fps_counter, nullptr},
                {"gamma", nullptr, &game::Opt().gamma},
                {"brightness", nullptr, &game::Opt().brightness},
                {"contrast", nullptr, &game::Opt().contrast},
                {"xbox_contrast", &game::Opt().xbox_contrast, nullptr}},
    .load = game::Load,                   // reads the key bindings and the choices kept by name from the settings file's toml::table
    .save = game::Save,                   // writes them into it
    .init = game::Init,                   // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = game::StartMouse,           // the game window is up: raw mouse input
    .message = game::Message,             // window messages first; true takes one
    .ui = app::DrawUi,                    // ImGui drawing each frame: the settings panel and the FPS counter
    .pad = game::Pad,                     // changes a polled pad: the panel's input, the keyboard and mouse
    .rumble = game::Rumble,               // the controllers' ports in multiplayer (common/controllers.cpp)
    .frame_aspect = game::Aspect,         // the frame is shown at the aspect ratio option's shape
    .supersample = game::Supersample,     // the SSAA option draws the frame larger (common/post_fx.cpp)
    .msaa = game::Msaa,                   // and the MSAA ones with several samples a pixel
    .tone = game::PictureTone,            // the GAMMA, BRIGHTNESS and CONTRAST options (common/picture.cpp)
    .title_ramp = game::TitleRamp,        // the XBOX CONTRAST option leaves the game's own curve out
    .screen_draw = game::ScreenDraw,      // 2D drawn for that shape (src/game/widescreen.cpp)
    .frame_colour = game::PictureColour,  // the COLORBLIND MODE option
    .stand_ins = game::PromptPictures,    // the keys' pictures in place of the buttons' (common/prompts.cpp)
    .stand_in = game::StandIn,            // and the RECOMP SETTINGS screen's (common/sheet_pictures.cpp)
    .draw_stand_in = game::DrawStandIn,
};
