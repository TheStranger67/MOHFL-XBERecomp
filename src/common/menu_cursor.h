#pragma once
#include <cstdint>

#include "core/input.h"

// The MOUSE IN MENUS option: Windows' own arrow over the game's menus. This side (menu_cursor.cpp) has the arrow, the
// buttons and the wheel; src/game/menu_mouse.cpp knows what lies under it.
namespace game {

struct MenuMouse {
    float x = 0, y = 0;   // in a 640x480 frame, the menus' picture
    bool moved = false;   // since the last frame
    bool select = false;  // the left button was pressed
    bool back = false;    // the right one
    int wheel = 0;        // notches, up positive
    bool held = false;    // the left button is down
};

// the game's thread, each frame a menu takes input; false while the mouse is not what the player navigates with
bool TakeMenuMouse(MenuMouse& m);
// what the arrow is over can be clicked: it is a hand
void PointAt(bool something);
bool InMenu();  // any thread: a menu took input within the last few frames

// window and input threads
void MenuPressed(bool left, bool right, int notches);
void MenuKeysUsed();       // a key or a controller navigates: the arrow goes until the mouse moves
bool MenuHasMouse();       // its buttons and wheel are the menu's, not the keys bound to them
bool SetMenuCursor();      // WM_SETCURSOR; false when it is not the menu's to set
void WindowClicked();      // a click brought the window to the front, which is all it does
void UpdateMenuCursor();   // often: shows or hides the arrow when that changed and the mouse does not move
void PlaceCursor(int x, int y);  // a test's arrow, in the window's pixels

// The directions a controller, or the keyboard as one, gives with its pad or stick: bits for up, down, left, right. And
// one for Y, which the game's screens are not told of.
constexpr uint32_t kYPressed = 1u << 4;
struct Directions {
    uint32_t held = 0, pressed = 0;  // the second since the last call
};
void NoteDirections(int port, const input::Pad& pad);
Directions TakeDirections();

}  // namespace game
