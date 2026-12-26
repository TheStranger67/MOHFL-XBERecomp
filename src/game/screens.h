#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "xdk/hle.h"

// The UI library the game's menus are made with. A player runs a set of screens; a screen is a file read into memory: a
// tree of elements with pictures and texts in layers, and a script that answers keys (menu_mouse.cpp, recomp_menu.cpp).
namespace screens {

// the player
constexpr uint32_t kPlayerFlags = 0x04, kPlayerCurrent = 0x24, kPlayerCount = 0x2C, kPlayerScreens = 0x30;
constexpr uint32_t kBusy = 2;                       // flags: a screen is being changed
constexpr uint32_t kScreenSize = 12;                // u16 group, u16 id, u32, data
constexpr uint32_t kElementSize = 20;               // state, layer count, layers, event count, events
constexpr uint32_t kActive = 0x04, kPlace = 0x08, kScale = 0x2C, kAlpha = 0x48;  // in its state, after its visible flag
constexpr uint32_t kPauseHolder = 0x2FA3E0;         // holds the pause screen's player, any other the front end's
constexpr uint32_t kPaused = 0x2FA3DC;              // byte: the game is
constexpr uint32_t kPauseId = 1;                     // the pause screen, of its own set
constexpr uint32_t kSendKey = 0x4F0B0;              // cdecl (player, controller from 1, key, 1, const float* 1, 0)
constexpr uint32_t kCommand = 0x50070;              // cdecl (command, group, id, count, const uint32_t* args, uint32_t* result)
constexpr uint32_t kPlaySound = 530, kStayAwake = 410;  // the second keeps the main menu from starting its film
enum Sound : uint32_t { kMoveSound = 0, kChooseSound = 1, kBackSound = 2, kOpenSound = 22, kTickSound = 23 };  // the front end's

// From a place on a screen to the frame's pixels: times the frame's scale, times the margin's, plus the margin. The
// margin is what the game leaves free for a TV's edges (widescreen.cpp).
constexpr uint32_t kFrameScale = 0x2FC0F4, kMarginScale = 0x2EAA9C, kMargin = 0x2EAAA4;  // floats for x and y

// the script's keys; the last two are a stick's axes
enum Key : uint8_t {
    kNoKey = 0, kUp = 2, kDown = 3, kLeft = 4, kRight = 5, kBackKey = 6, kSelect = 7, kKeyX = 8,
    kKeyY = 9,  // B too sends this one, and Y sends none
    kStickX = 0x10, kStickY = 0x11,
};

inline float F32(uint32_t addr) {
    float f;
    std::memcpy(&f, kernel::HostPtr(addr), sizeof(f));
    return f;
}
inline void WF32(uint32_t addr, float f) { std::memcpy(kernel::HostPtr(addr), &f, sizeof(f)); }
inline uint32_t R16(uint32_t addr) { return *static_cast<const uint16_t*>(kernel::HostPtr(addr)); }
inline uint8_t R8(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }

// the entry of the player's screen that is up, 0 for none or while one gives way to another
inline uint32_t CurrentOf(uint32_t player) {
    using kernel::R32;
    if (!player || !R32(player + kPlayerCount) || (R32(player + kPlayerFlags) & kBusy)) return 0;
    uint32_t current = R32(player + kPlayerCurrent);
    if (current >= R32(player + kPlayerCount)) return 0;
    return R32(player + kPlayerScreens) + kScreenSize * current;
}
inline uint32_t Current(uint32_t holder) { return CurrentOf(kernel::R32(holder)); }

// What is drawn fills the frame or keeps the margin (widescreen.cpp): each frame for a set of screens that takes the
// controllers, and each frame of play, when none does.
void MarginOnScreen(uint32_t holder);
void MarginInPlay();

inline void Command(X86Context& ctx, uint32_t command, uint32_t count, uint32_t argument) {
    ctx.esp -= 16;
    uint32_t args = ctx.esp, result = ctx.esp + 4;
    kernel::W32(args, argument);
    kernel::CallGuest(ctx, kCommand, {command, 0, 0, count, args, result});
    ctx.esp += 16;
}

}  // namespace screens
