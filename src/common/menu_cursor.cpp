// The mouse's arrow in the game's menus, see menu_cursor.h. The game's thread asks where it is once a frame; the window's
// thread notes the presses, so that one shorter than a frame counts too.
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
#include <utility>

#include "app/app.h"
#include "common/aspect.h"
#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "common/menu.h"
#include "common/menu_cursor.h"
#include "common/options.h"
#include "common/prompts.h"

namespace game {

namespace {

constexpr uint64_t kInMenuMs = 150;     // a menu took input this recently
constexpr uint64_t kPressMs = 250;      // a press older than this was for something else
constexpr uint64_t kActivateMs = 200;   // WindowClicked
constexpr int kMoved = 2;               // pixels, past a resting mouse's tremble

std::atomic<uint64_t> g_menu_ms{0};
std::atomic<uint64_t> g_press_ms[2] = {};  // the left button, the right one
std::atomic<int> g_notches{0};
std::atomic<uint64_t> g_activate_ms{0};
std::atomic<bool> g_used{false};   // the mouse navigates, not the keys or a controller
std::atomic<bool> g_hand{false};   // PointAt
std::atomic<LONG> g_test_x{-1}, g_test_y{-1};
constexpr int kPorts = 4;
std::atomic<uint32_t> g_directions[kPorts] = {}, g_pressed{0};

enum class Shape { Game, None, Arrow, Hand };  // Game: not a menu's to set

uint64_t Now() { return GetTickCount64(); }

Shape Wanted() {
    if (!Opt().menu_mouse || app::MenuOpen() || !InMenu()) return Shape::Game;
    if (!g_used) return Shape::None;
    return g_hand ? Shape::Hand : Shape::Arrow;
}

bool Pressed(int button) {
    uint64_t at = g_press_ms[button].exchange(0);
    return at && Now() - at < kPressMs;
}

bool LeftHeld() {
    if (script::On()) return script::Down(VK_LBUTTON);
    // the button as it lies
    return GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) < 0;
}

// the arrow in the window's client area; false when it is outside of it or over another window
bool Cursor(HWND hwnd, const RECT& client, POINT& p) {
    if (script::On() && g_test_x >= 0) {
        p = {g_test_x, g_test_y};
    } else {
        if (!GetCursorPos(&p) || GetAncestor(WindowFromPoint(p), GA_ROOT) != hwnd) return false;
        ScreenToClient(hwnd, &p);
    }
    return PtInRect(&client, p);
}

}  // namespace

bool InMenu() { return Now() - g_menu_ms < kInMenuMs; }

bool TakeMenuMouse(MenuMouse& m) {
    static POINT last = {-1, -1};
    HWND hwnd = static_cast<HWND>(app::Window());
    bool fresh = !InMenu();  // just opened: what was pressed before was not for it
    g_menu_ms = Now();
    bool select = Pressed(0), back = Pressed(1);
    int notches = g_notches.exchange(0);
    RECT client = {};
    POINT p;
    if (!hwnd || !Opt().menu_mouse || app::MenuOpen() || !HasInput() || !GetClientRect(hwnd, &client) ||
        !Cursor(hwnd, client, p)) {
        g_hand = false;
        return false;
    }
    if (fresh) last = p;
    m.moved = std::abs(p.x - last.x) + std::abs(p.y - last.y) >= kMoved;
    if (m.moved) last = p;
    if (!fresh) {
        m.select = select;
        m.back = back;
        m.wheel = notches;
        m.held = LeftHeld();
    }
    if (m.moved || m.select || m.back || m.wheel) {
        // the arrow back after the keys points at something again
        if (!g_used.exchange(true)) m.moved = true;
        NoteKeyboard();
    }
    // the frame as shown, and the menu's picture in its middle
    float w = float(client.right), h = float(client.bottom), aspect = app::FrameAspect();
    float shown = std::min(w, h * aspect), height = shown / aspect, width = height * MenuShape();
    m.x = (float(p.x) + 0.5f - (w - width) / 2) / width * 640;
    m.y = (float(p.y) + 0.5f - (h - height) / 2) / height * 480;
    return g_used;
}

void PointAt(bool something) { g_hand = something; }

void MenuPressed(bool left, bool right, int notches) {
    if (!MenuHasMouse() || app::MenuOpen() || Now() - g_activate_ms < kActivateMs) return;
    if (GetSystemMetrics(SM_SWAPBUTTON)) std::swap(left, right);  // raw input has the buttons as they lie
    if (left) g_press_ms[0] = Now();
    if (right) g_press_ms[1] = Now();
    g_notches += notches;
}

void MenuKeysUsed() { g_used = false; }

bool MenuHasMouse() { return Opt().menu_mouse && InMenu(); }

bool SetMenuCursor() {
    Shape shape = Wanted();
    if (shape == Shape::Game) return false;
    LPCWSTR name = shape == Shape::Hand ? IDC_HAND : IDC_ARROW;
    SetCursor(shape == Shape::None ? nullptr : LoadCursorW(nullptr, name));
    return true;
}

void WindowClicked() { g_activate_ms = Now(); }

void UpdateMenuCursor() {
    static std::atomic<Shape> shown{Shape::Game};
    Shape shape = Wanted();
    if (shown.exchange(shape) == shape) return;
    if (shape != Shape::Game) ClipCursor(nullptr);  // play kept it in the window
    HWND hwnd = static_cast<HWND>(app::Window());
    POINT p;
    // Windows asks for the cursor only when the mouse moves
    if (hwnd && GetCursorPos(&p) && WindowFromPoint(p) == hwnd)
        PostMessageW(hwnd, WM_SETCURSOR, WPARAM(hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}

void PlaceCursor(int x, int y) {
    g_test_x = x;
    g_test_y = y;
}

void NoteDirections(int port, const input::Pad& pad) {
    constexpr int kStick = 16000, kYButton = 3, kButtonDown = 0x40;
    if (port < 0 || port >= kPorts) return;
    uint32_t now = pad.buttons & 0xF;
    if (pad.analog[kYButton] > kButtonDown) now |= kYPressed;
    now |= uint32_t(pad.ly > kStick) | uint32_t(pad.ly < -kStick) << 1 | uint32_t(pad.lx < -kStick) << 2 |
           uint32_t(pad.lx > kStick) << 3;
    g_pressed |= now & ~g_directions[port].exchange(now);
}

Directions TakeDirections() {
    Directions d;
    for (const std::atomic<uint32_t>& held : g_directions) d.held |= held;
    d.pressed = g_pressed.exchange(0);
    return d;
}

}  // namespace game
