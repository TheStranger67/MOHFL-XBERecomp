#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/input.h"

// the keyboard and mouse as a controller (keyboard_mouse.cpp)
namespace game {

void StartMouse(void* hwnd);                  // GameInfo::window
void OnRawInput(void* hwnd, intptr_t handle);  // window thread, WM_INPUT
input::Pad Keyboard(int port);                // the held keys as the pad on that port
// raw mouse counts since the last call; true when the mouse aims and moved
bool TakeMouse(int32_t& dx, int32_t& dy);
// the settings panel took or gave back the input: the cursor clip goes, and held keys and controller buttons wait for
// release before the game sees them again
void ReleaseInput();
void SettlePads();                          // every controller's held buttons wait for their release
void SettleKeys();                          // and the held keys
void SettlePad(int port, input::Pad& pad);  // a controller's buttons, held back until released after ReleaseInput

// actions the keyboard and mouse can be bound to, key names comma separated
// letter, digit and symbol keys bind by position as the US key there; Binding shows the player's labels
struct Action {
    const char* id;
    const char* label;
    const char* defaults;
};
const Action* Actions(size_t* count);
std::string Binding(size_t action);
std::string MainKey(std::string_view action);  // the first of them, for the action's id; empty when it has none
// slot 0 the key, 1 its alternate (the panel's second box); vk 0 clears the slot. A key the other slot has moves.
// Neither leaves the settings panel without a key.
void Bind(size_t action, int vk, int slot = 0);
void ResetBindings();
void LoadBindings();    // after the settings load
int PressedKey();       // a bindable key or mouse button held now, 0 for none
bool PanelKey(int vk);  // the settings panel is bound to this key and no key capture wants it
bool HostKey(std::string_view action, int vk);  // the same for any action the window's keys act on

// for src/game
void MarkInPlay();  // the game updated the player: in play, not in a menu or paused
bool InPlay();      // it did within the last few frames
bool TakeResume();  // the pause key was pressed out of play since the last call
void Resume();      // as if it was
bool WalkHeld();    // the walk key is
constexpr int kGrenadeKey = -1;
int TakeWeaponKey();         // the weapon key pressed since the last call: 1 for the first weapon, kGrenadeKey, 0 for none
bool GrenadeHeld();          // the grenade key is
void TakeFire(bool taken, bool held);  // while taken fire is held or not by this, and its own key does nothing
void SetScoped(bool scoped); // the player looks through a scope: the wheel zooms there
int TakeZoom();              // the wheel's notches there since the last call, in positive
void PressButton(int button);  // as a key does, for a moment: 0-7 A B X Y ..., 8-11 the d-pad's up down left right
bool HasInput();    // any thread: the game's window has the focus

// src/game/layout.cpp: presses what the port's controller layout has for one of the game's actions, nothing if it has no
// such action. One that is an axis goes to the end `direction` names, by `reach` on a stick. False while the game has no
// layout.
bool PressAction(int port, input::Pad& pad, int action, int direction, int16_t reach);

// dev_script.cpp
void AddMouse(int32_t dx, int32_t dy);
void TurnWheel(int notches);  // up positive
int KeyCode(const std::string& name);  // a key name's code, 0 for none

}  // namespace game
