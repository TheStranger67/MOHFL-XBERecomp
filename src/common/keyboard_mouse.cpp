// Keyboard and mouse as a controller, while the game window has the focus. Alone they are on the first port, where a
// real controller still works: the keys add their buttons, and a held movement key takes over its stick. In multiplayer
// they are a player of their own (controllers.cpp). The mouse aims through src/game/mouse_aim.cpp, which takes its raw
// counts when the game turns the view. Every key is an action the settings panel (menu.cpp) can bind again; the bindings
// are kept in the settings file's [keys].
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <mutex>
#include <string_view>
#include <vector>

#include "app/app.h"
#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "common/menu.h"
#include "common/menu_cursor.h"
#include "common/options.h"
#include "common/prompts.h"

namespace game {

namespace {

constexpr int16_t kFull = 32767;
// Two movement keys at once: the game does not limit a diagonal's speed, which a stick's round gate does. It takes the
// first quarter of each axis as dead and stretches the rest, so this much of the stick moves at 0.71 each way.
constexpr int16_t kDiagonal = int16_t(kFull * 0.78);

// What an action presses. In play that is whatever the game's controller layout has for its own action (PressAction),
// so a key keeps its meaning in each of the game's layouts. In the menus, and for the keys that are no action of the
// game's, it is a button: 0-7 the analog buttons A B X Y black white, left and right trigger; 8-15 the button bits dpad
// up down left right, start, back, the thumbs.
struct Target {
    Action action;
    int button;
    int game_action = 0;
};
// the buttons that are none
constexpr int kHostKey = -1;    // the window's key messages act on it, the pad never has it
constexpr int kPauseKey = -2;   // PauseButton
constexpr int kWalkKey = -3;    // WalkHeld
constexpr int kGrenades = -4;   // TakeWeaponKey, as are kFirstWeapon and those below it
constexpr int kForward = -10, kBack = -11, kLeft = -12, kRight = -13;
constexpr int kFirstWeapon = -21, kLastWeapon = kFirstWeapon - 7;
constexpr int kFirstButtonBit = 8;
constexpr int kButtonB = 1, kButtonFire = 7, kButtonStart = 12;
// the game's axes, for PressAction: forward and left are their negative ends
constexpr int kMoveAxis = 7, kStrafeAxis = 8;
// the buttons are the Sharpshooter layout's, the game's default
constexpr Target kActions[] = {
    {{"move_forward", "MOVE FORWARD", "W"}, kForward},
    {{"move_back", "MOVE BACK", "S"}, kBack},
    {{"move_left", "MOVE LEFT, LEAN LEFT WHEN AIMING", "A"}, kLeft},
    {{"move_right", "MOVE RIGHT, LEAN RIGHT WHEN AIMING", "D"}, kRight},
    {{"walk", "WALK (HOLD)", "Shift"}, kWalkKey},
    {{"fire", "FIRE", "LMB"}, kButtonFire, 0x0E},
    {{"aim", "AIM", "RMB"}, 6, 0x10},
    {{"reload", "RELOAD", "R"}, 2, 0x0F},
    {{"melee", "MELEE ATTACK", "V,MMB"}, 15, 0x15},
    {{"next_weapon", "NEXT WEAPON", "Wheel Down,Q"}, 4, 0x13},
    {{"previous_weapon", "PREVIOUS WEAPON", "Wheel Up,Z"}, 5, 0x14},
    {{"grenade", "THROW GRENADE (HOLD)", "G"}, kGrenades},
    {{"weapon_1", "WEAPON 1", "1"}, kFirstWeapon},
    {{"weapon_2", "WEAPON 2", "2"}, kFirstWeapon - 1},
    {{"weapon_3", "WEAPON 3", "3"}, kFirstWeapon - 2},
    {{"weapon_4", "WEAPON 4", "4"}, kFirstWeapon - 3},
    {{"weapon_5", "WEAPON 5", "5"}, kFirstWeapon - 4},
    {{"weapon_6", "WEAPON 6", "6"}, kFirstWeapon - 5},
    {{"weapon_7", "WEAPON 7", "7"}, kFirstWeapon - 6},
    {{"weapon_8", "WEAPON 8", "8"}, kLastWeapon},
    {{"jump", "JUMP", "Space"}, 3, 0x0B},
    {{"crouch", "CROUCH", "Ctrl,C"}, kButtonB, 0x0C},
    {{"action", "ACTION, MENU SELECT", "E"}, 0, 0x0D},
    {{"center_view", "CENTER VIEW", "Home"}, 14, 0x16},
    {{"objectives", "CALL HQ", "Tab"}, 13},
    {{"dpad_up", "D-PAD UP, SNIPER ZOOM", "Up"}, 8},
    {{"dpad_down", "D-PAD DOWN, SNIPER ZOOM", "Down"}, 9},
    {{"dpad_left", "D-PAD LEFT, HUD ON / OFF", "Left,H"}, 10},
    {{"dpad_right", "D-PAD RIGHT", "Right"}, 11},
    {{"pause", "PAUSE, MENU BACK", "Escape"}, kPauseKey},
    {{"start", "START", "Enter"}, kButtonStart},
    {{"settings_panel", "SETTINGS PANEL", "F10"}, kHostKey},
};
constexpr size_t kCount = std::size(kActions);
constexpr size_t ActionIndex(std::string_view id) {
    size_t i = 0;
    while (kActions[i].action.id != id) i++;
    return i;
}
constexpr size_t kPanelAction = ActionIndex("settings_panel");

// The wheel binds as two keys, codes Windows leaves unassigned. A notch holds what is bound to it for one tap.
constexpr int kWheelUp = 0x0E;
constexpr int kWheelDown = 0x0F;
constexpr uint64_t kTapMs = 80;
constexpr uint64_t kCaptureMs = 250;  // PressedKey asked this recently: a key capture is up

struct Name {
    int vk;
    const char* name;
};
// F3 stays with the host (its thread dump)
constexpr Name kNames[] = {
    {VK_LBUTTON, "LMB"}, {VK_RBUTTON, "RMB"}, {VK_MBUTTON, "MMB"}, {VK_XBUTTON1, "Mouse4"}, {VK_XBUTTON2, "Mouse5"},
    {kWheelUp, "Wheel Up"}, {kWheelDown, "Wheel Down"},
    {VK_SPACE, "Space"}, {VK_RETURN, "Enter"}, {VK_ESCAPE, "Escape"}, {VK_BACK, "Backspace"}, {VK_TAB, "Tab"},
    {VK_SHIFT, "Shift"}, {VK_CONTROL, "Ctrl"}, {VK_MENU, "Alt"}, {VK_CAPITAL, "CapsLock"},
    {VK_UP, "Up"}, {VK_DOWN, "Down"}, {VK_LEFT, "Left"}, {VK_RIGHT, "Right"},
    {VK_INSERT, "Insert"}, {VK_DELETE, "Delete"}, {VK_HOME, "Home"}, {VK_END, "End"},
    {VK_PRIOR, "PageUp"}, {VK_NEXT, "PageDown"},
    {'A', "A"}, {'B', "B"}, {'C', "C"}, {'D', "D"}, {'E', "E"}, {'F', "F"}, {'G', "G"}, {'H', "H"}, {'I', "I"},
    {'J', "J"}, {'K', "K"}, {'L', "L"}, {'M', "M"}, {'N', "N"}, {'O', "O"}, {'P', "P"}, {'Q', "Q"}, {'R', "R"},
    {'S', "S"}, {'T', "T"}, {'U', "U"}, {'V', "V"}, {'W', "W"}, {'X', "X"}, {'Y', "Y"}, {'Z', "Z"},
    {'0', "0"}, {'1', "1"}, {'2', "2"}, {'3', "3"}, {'4', "4"}, {'5', "5"}, {'6', "6"}, {'7', "7"}, {'8', "8"},
    {'9', "9"},
    {VK_F1, "F1"}, {VK_F2, "F2"}, {VK_F4, "F4"}, {VK_F5, "F5"}, {VK_F6, "F6"}, {VK_F7, "F7"},
    {VK_F8, "F8"}, {VK_F9, "F9"}, {VK_F10, "F10"}, {VK_F11, "F11"}, {VK_F12, "F12"},
    {VK_NUMPAD0, "Numpad0"}, {VK_NUMPAD1, "Numpad1"}, {VK_NUMPAD2, "Numpad2"}, {VK_NUMPAD3, "Numpad3"},
    {VK_NUMPAD4, "Numpad4"}, {VK_NUMPAD5, "Numpad5"}, {VK_NUMPAD6, "Numpad6"}, {VK_NUMPAD7, "Numpad7"},
    {VK_NUMPAD8, "Numpad8"}, {VK_NUMPAD9, "Numpad9"}, {VK_ADD, "NumpadPlus"}, {VK_SUBTRACT, "NumpadMinus"},
    {VK_MULTIPLY, "NumpadStar"}, {VK_DIVIDE, "NumpadSlash"}, {VK_DECIMAL, "NumpadPeriod"},
    {VK_OEM_3, "Backtick"}, {VK_OEM_MINUS, "Minus"}, {VK_OEM_PLUS, "Equals"}, {VK_OEM_4, "LBracket"},
    {VK_OEM_6, "RBracket"}, {VK_OEM_5, "Backslash"}, {VK_OEM_1, "Semicolon"}, {VK_OEM_7, "Quote"},
    {VK_OEM_COMMA, "Comma"}, {VK_OEM_PERIOD, "Period"}, {VK_OEM_2, "Slash"},
};

// US layout scan codes of the keys that move with the layout: a bind names the US key at that position
struct Position {
    int vk;
    UINT scan;
};
constexpr Position kPositions[] = {
    {'1', 0x02}, {'2', 0x03}, {'3', 0x04}, {'4', 0x05}, {'5', 0x06}, {'6', 0x07}, {'7', 0x08}, {'8', 0x09},
    {'9', 0x0A}, {'0', 0x0B}, {VK_OEM_MINUS, 0x0C}, {VK_OEM_PLUS, 0x0D},
    {'Q', 0x10}, {'W', 0x11}, {'E', 0x12}, {'R', 0x13}, {'T', 0x14}, {'Y', 0x15}, {'U', 0x16}, {'I', 0x17},
    {'O', 0x18}, {'P', 0x19}, {VK_OEM_4, 0x1A}, {VK_OEM_6, 0x1B},
    {'A', 0x1E}, {'S', 0x1F}, {'D', 0x20}, {'F', 0x21}, {'G', 0x22}, {'H', 0x23}, {'J', 0x24}, {'K', 0x25},
    {'L', 0x26}, {VK_OEM_1, 0x27}, {VK_OEM_7, 0x28}, {VK_OEM_3, 0x29}, {VK_OEM_5, 0x2B},
    {'Z', 0x2C}, {'X', 0x2D}, {'C', 0x2E}, {'V', 0x2F}, {'B', 0x30}, {'N', 0x31}, {'M', 0x32},
    {VK_OEM_COMMA, 0x33}, {VK_OEM_PERIOD, 0x34}, {VK_OEM_2, 0x35},
};

constexpr int kPorts = 4;
constexpr uint8_t kAnalogPressed = 0x20;  // a resting analog button may read a little above 0

HWND g_hwnd = nullptr;
// raw mouse counts since the game last took them (mouse_aim.cpp, once a game frame)
std::atomic<int32_t> g_dx{0}, g_dy{0};
std::atomic<uint64_t> g_wheel_ms[2] = {};  // the last notch up, down
std::atomic<uint64_t> g_capture_ms{0};     // PressedKey
std::atomic<bool> g_settle{false};         // held keys wait for release
std::atomic<bool> g_pad_settle[kPorts] = {};  // a controller's held buttons wait for release

using Binds = std::array<std::vector<int>, kCount>;
std::mutex g_bind_lock;
Binds g_binds;
std::atomic<uint64_t> g_play_ms{0};        // MarkInPlay
constexpr uint64_t kInPlayMs = 150;        // the player updated this recently: in play, not in a menu
// the mouse is in use once it moves this many counts within this time
constexpr int32_t kMouseUse = 24;
constexpr uint64_t kMouseUseMs = 300;
std::atomic<bool> g_resume{false};         // TakeResume
std::atomic<bool> g_walk{false};           // WalkHeld
std::atomic<int> g_weapon_key{0};          // TakeWeaponKey
std::atomic<bool> g_grenade{false};        // GrenadeHeld
std::atomic<bool> g_fire_taken{false}, g_fire_held{false};  // TakeFire
std::atomic<bool> g_scoped{false};         // WheelZooms
std::atomic<int> g_zoom{0};                // TakeZoom

uint64_t NowMs() {
    auto since = std::chrono::steady_clock::now().time_since_epoch();
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(since).count()) + 1;
}

bool Focused() {
    if (script::On()) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

int Vk(const std::string& name) {
    for (const Name& n : kNames)
        if (_stricmp(n.name, name.c_str()) == 0) return n.vk;
    return 0;
}

const char* NameOf(int vk) {
    for (const Name& n : kNames)
        if (n.vk == vk) return n.name;
    return nullptr;
}

UINT ScanOf(int vk) {
    for (const Position& p : kPositions)
        if (p.vk == vk) return p.scan;
    return 0;
}

// the keyboard layout the player types with, switched per window thread
HKL Layout() { return GetKeyboardLayout(g_hwnd ? GetWindowThreadProcessId(g_hwnd, nullptr) : 0); }

// the key the current layout has at the bind's position
int LiveVk(int vk) {
    UINT scan = ScanOf(vk);
    if (!scan) return vk;
    UINT live = MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK_EX, Layout());
    return live ? int(live) : vk;
}

// a key the window was sent, as the position bound to it
int PositionVk(int live) {
    if (NameOf(live) && !ScanOf(live)) return live;
    UINT scan = MapVirtualKeyExW(UINT(live), MAPVK_VK_TO_VSC, Layout());
    for (const Position& p : kPositions)
        if (p.scan == scan) return p.vk;
    return live;
}

// the key as the player's keyboard labels it
std::string Label(int vk) {
    int live = LiveVk(vk);
    if (live == vk) return NameOf(vk);
    bool alnum = (live >= 'A' && live <= 'Z') || (live >= '0' && live <= '9');
    if (alnum) return std::string(1, char(live));
    // the top bit flags a dead key
    UINT c = MapVirtualKeyExW(UINT(live), MAPVK_VK_TO_CHAR, Layout()) & 0x7FFF;
    // a comma would split the key list
    if (c == ',') return NameOf(VK_OEM_COMMA);
    if (c > ' ' && c < 0x7F) return std::string(1, char(c));
    return NameOf(vk);
}

std::vector<int> Parse(const std::string& list) {
    std::vector<int> out;
    size_t start = 0;
    while (start <= list.size()) {
        size_t comma = list.find(',', start);
        if (comma == std::string::npos) comma = list.size();
        if (int vk = Vk(list.substr(start, comma - start))) out.push_back(vk);
        start = comma + 1;
    }
    return out;
}

// the saved names, or the player's labels for the panel
std::string Join(const std::vector<int>& vks, bool labels = false) {
    std::string s;
    for (int vk : vks) {
        if (!s.empty()) s += ',';
        s += labels ? Label(vk) : NameOf(vk);
    }
    return s;
}

bool Wheel(int vk) { return vk == kWheelUp || vk == kWheelDown; }

bool Down(int vk) {
    if (Wheel(vk)) return NowMs() - g_wheel_ms[vk == kWheelDown] < kTapMs;
    if (script::On()) return script::Down(vk);
    return GetAsyncKeyState(LiveVk(vk)) < 0;
}

bool MouseKey(int vk) {
    return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2 ||
           Wheel(vk);
}

// the player looks through a scope: the wheel is its zoom
bool WheelZooms() { return g_scoped && InPlay(); }

// Held for the game. A mouse button or a wheel's notch that began in a menu under the arrow is a click there
// (menu_cursor.cpp), and is no key bound to it until it is let go: the click on CONTINUE does not fire. No more is a
// notch that began in a scope, where it zooms.
bool HeldForGame(int vk) {
    static std::array<std::atomic<bool>, 256> taken{};
    bool down = Down(vk);
    if (!MouseKey(vk)) return down;
    std::atomic<bool>& others = taken[size_t(vk)];
    if (!down) others = false;
    else if (MenuHasMouse() || (Wheel(vk) && WheelZooms())) others = true;
    return down && !others;
}

// presses of a menu's own (PressButton), each until its time
std::atomic<uint64_t> g_press_until[16] = {};

Binds CopyBinds() {
    std::lock_guard lock(g_bind_lock);
    return g_binds;
}

// keys held from before the game had the input wait for release; true once none is held
bool UpdateSettle(const Binds& binds) {
    if (!g_settle) return true;
    for (const std::vector<int>& keys : binds)
        if (std::any_of(keys.begin(), keys.end(), Down)) return false;
    g_settle = false;
    return true;
}

// The button the pause key presses, -1 for none: Start in play; B in a menu, and the pause screen, which has no button
// to leave it, is left through TakeResume. A press keeps the meaning it began with and ends once the game has answered:
// the Escape that pauses must not go on to leave the pause screen.
int PauseButton(bool down) {
    static std::mutex lock;  // the ports are polled by the game and by the runtime's connection check
    static bool was_down = false, began_in_play = false;
    std::lock_guard guard(lock);
    bool in_play = InPlay();
    if (down && !was_down) {
        began_in_play = in_play;
        g_resume = !in_play;
    }
    was_down = down;
    if (!down || in_play != began_in_play) return -1;
    return in_play ? kButtonStart : kButtonB;
}

// Fire's key as the game gets it. After TakeFire it counts again once it is let go.
bool Fire(bool down) {
    static std::atomic<bool> waits{false};
    if (g_fire_taken) {
        waits = true;
        return g_fire_held;
    }
    if (!down) waits = false;
    return down && !waits;
}

// the cursor stays inside the window while the mouse looks
void ClipToWindow(HWND hwnd) {
    RECT client, current;
    GetClientRect(hwnd, &client);
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
    if (!GetClipCursor(&current) || !EqualRect(&client, &current)) ClipCursor(&client);
}

}  // namespace

void StartMouse(void* hwnd) {
    g_hwnd = static_cast<HWND>(hwnd);
    constexpr USHORT kUsagePageGeneric = 0x01, kUsageMouse = 0x02;
    RAWINPUTDEVICE mouse{kUsagePageGeneric, kUsageMouse, 0, g_hwnd};
    RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
}

void OnRawInput(void* hwnd, intptr_t handle) {
    RAWINPUT raw;
    UINT size = sizeof(raw);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(handle), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) ==
        UINT(-1))
        return;
    if (raw.header.dwType != RIM_TYPEMOUSE || !Focused()) return;
    const RAWMOUSE& m = raw.data.mouse;
    // a test's mouse is its script's
    if (!script::On()) {
        if (m.usButtonFlags & RI_MOUSE_WHEEL) TurnWheel(SHORT(m.usButtonData) < 0 ? -1 : 1);
        MenuPressed(m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN, m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN, 0);
    }
    if (!Opt().mouse_look || app::MenuOpen() || (m.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    if (!MenuHasMouse()) ClipToWindow(static_cast<HWND>(hwnd));
    AddMouse(m.lLastX, m.lLastY);
}

void TurnWheel(int notches) {
    if (!notches) return;
    // noted while the settings panel is open too, so its key capture sees the wheel
    g_wheel_ms[notches < 0] = NowMs();
    MenuPressed(false, false, notches);
    if (WheelZooms() && !app::MenuOpen()) {
        NoteKeyboard();
        g_zoom += notches;
    }
}

void AddMouse(int32_t dx, int32_t dy) {
    // a hand on the mouse, not a bumped desk
    static std::atomic<int32_t> moved{0};
    static std::atomic<uint64_t> began{0};
    if (NowMs() - began > kMouseUseMs) began = NowMs(), moved = 0;
    if ((moved += std::abs(dx) + std::abs(dy)) >= kMouseUse) NoteKeyboard();
    g_dx += dx;
    g_dy += dy;
}

input::Pad Keyboard(int port) {
    static std::array<std::atomic<bool>, kCount> was_down{};
    input::Pad pad{.connected = true};
    if (!Focused() || app::MenuOpen()) {
        g_settle = true;
        g_walk = g_grenade = false;
        return pad;
    }
    Binds binds = CopyBinds();
    if (!UpdateSettle(binds)) return pad;
    auto press = [&](int b) {
        if (b >= kFirstButtonBit) pad.buttons |= uint16_t(1u << (b - kFirstButtonBit));
        else if (b >= 0) pad.analog[b] = 0xFF;
    };
    bool in_play = InPlay();
    int x = 0, y = 0;  // to the right, forward
    for (size_t i = 0; i < kCount; i++) {
        const Target& t = kActions[i];
        if (t.button == kHostKey) continue;
        // every key is asked, so that one let go is seen
        bool down = false;
        for (int vk : binds[i]) down |= HeldForGame(vk);
        if (down) {
            NoteKeyboard();
            MenuKeysUsed();
        }
        if (t.button == kButtonFire && in_play) down = Fire(down);
        bool pressed = !was_down[i].exchange(down) && down;
        if (t.button == kWalkKey) g_walk = down;
        if (t.button == kGrenades) g_grenade = down;
        if (pressed && in_play && t.button == kGrenades) g_weapon_key = kGrenadeKey;
        if (pressed && in_play && t.button <= kFirstWeapon && t.button >= kLastWeapon)
            g_weapon_key = kFirstWeapon - t.button + 1;
        if (t.button == kPauseKey) {
            press(PauseButton(down));
            continue;
        }
        if (!down) continue;
        x += (t.button == kRight) - (t.button == kLeft);
        y += (t.button == kForward) - (t.button == kBack);
        if (!in_play || !t.game_action || !PressAction(port, pad, t.game_action, 1, kFull)) press(t.button);
    }
    for (int b = 0; b < int(std::size(g_press_until)); b++)
        if (NowMs() < g_press_until[b]) press(b);
    int16_t reach = x && y ? kDiagonal : kFull;
    if (x && !(in_play && PressAction(port, pad, kStrafeAxis, x, reach))) pad.lx = int16_t(x * reach);
    if (y && !(in_play && PressAction(port, pad, kMoveAxis, -y, reach))) pad.ly = int16_t(y * reach);
    return pad;
}

void MarkInPlay() { g_play_ms = NowMs(); }

bool InPlay() { return NowMs() - g_play_ms < kInPlayMs; }

bool TakeResume() { return g_resume.exchange(false); }

bool WalkHeld() { return g_walk; }

int TakeWeaponKey() { return g_weapon_key.exchange(0); }

bool GrenadeHeld() { return g_grenade; }

void TakeFire(bool taken, bool held) {
    g_fire_held = held;
    g_fire_taken = taken;
}

void SetScoped(bool scoped) { g_scoped = scoped; }

int TakeZoom() { return g_zoom.exchange(0); }

void Resume() { g_resume = true; }

bool HasInput() { return Focused(); }

void PressButton(int button) {
    if (button >= 0 && button < int(std::size(g_press_until))) g_press_until[button] = NowMs() + kTapMs;
}

int KeyCode(const std::string& name) { return Vk(name); }

bool TakeMouse(int32_t& dx, int32_t& dy) {
    dx = g_dx.exchange(0);
    dy = g_dy.exchange(0);
    return Opt().mouse_look && Focused() && !app::MenuOpen() && (dx || dy);
}

void ReleaseInput() {
    ClipCursor(nullptr);
    SettleKeys();
    SettlePads();
}

void SettleKeys() { g_settle = true; }

void SettlePads() {
    for (std::atomic<bool>& settle : g_pad_settle) settle = true;
}

void SettlePad(int port, input::Pad& pad) {
    if (port < 0 || port >= kPorts || !g_pad_settle[port]) return;
    auto pressed = [](uint8_t a) { return a > kAnalogPressed; };
    if (!pad.buttons && std::none_of(std::begin(pad.analog), std::end(pad.analog), pressed)) {
        g_pad_settle[port] = false;
        return;
    }
    pad.buttons = 0;
    std::fill(std::begin(pad.analog), std::end(pad.analog), uint8_t(0));
}

const Action* Actions(size_t* count) {
    static const auto list = [] {
        std::array<Action, kCount> a{};
        for (size_t i = 0; i < kCount; i++) a[i] = kActions[i].action;
        return a;
    }();
    *count = kCount;
    return list.data();
}

std::string Binding(size_t action) {
    std::lock_guard lock(g_bind_lock);
    return action < kCount ? Join(g_binds[action], true) : std::string();
}

std::string MainKey(std::string_view action) {
    std::lock_guard lock(g_bind_lock);
    for (size_t i = 0; i < kCount; i++)
        if (kActions[i].action.id == action) return g_binds[i].empty() ? std::string() : Label(g_binds[i][0]);
    return {};
}

void Bind(size_t action, int vk, int slot) {
    if (action >= kCount || slot < 0 || slot > 1 || (vk && !NameOf(vk))) return;
    // the host keys act on the window's key messages, which mouse buttons do not send
    if (kActions[action].button == kHostKey && MouseKey(vk)) return;
    {
        std::lock_guard lock(g_bind_lock);
        std::vector<int>& keys = g_binds[action];
        int slots[2] = {0, 0};
        for (size_t i = 0; i < keys.size() && i < 2; i++) slots[i] = keys[i];
        if (vk && slots[1 - slot] == vk) slots[1 - slot] = 0;
        slots[slot] = vk;
        // the settings panel with no key would leave a keyboard player no way back into it
        if (!slots[0] && !slots[1] && action == kPanelAction) return;
        keys.clear();
        for (int k : slots)
            if (k) keys.push_back(k);
        Opt().keys[kActions[action].action.id] = Join(keys);
    }
    app::Save();
}

void ResetBindings() {
    Opt().keys.clear();
    LoadBindings();
    app::Save();
}

void LoadBindings() {
    std::lock_guard lock(g_bind_lock);
    const auto& keys = Opt().keys;
    for (size_t i = 0; i < kCount; i++) {
        auto it = keys.find(kActions[i].action.id);
        g_binds[i] = Parse(it != keys.end() ? it->second : kActions[i].action.defaults);
        if (g_binds[i].empty() && i == kPanelAction) g_binds[i] = Parse(kActions[i].action.defaults);
    }
}

int PressedKey() {
    g_capture_ms = NowMs();
    for (const Name& n : kNames)
        if (Down(n.vk)) return n.vk;
    return 0;
}

bool HostKey(std::string_view action, int vk) {
    if (NowMs() - g_capture_ms <= kCaptureMs) return false;
    std::lock_guard lock(g_bind_lock);
    for (size_t i = 0; i < kCount; i++) {
        if (kActions[i].action.id != action) continue;
        const std::vector<int>& keys = g_binds[i];
        return std::find(keys.begin(), keys.end(), PositionVk(vk)) != keys.end();
    }
    return false;
}

bool PanelKey(int vk) { return HostKey("settings_panel", vk); }

}  // namespace game
