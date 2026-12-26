#pragma once
#include "common/menu_cursor.h"
#include "game/screens.h"

// RECOMP SETTINGS in the game's Options (recomp_menu.cpp)
namespace recomp_menu {

constexpr int kOptionsItem = 6;    // its place among the Options screen's items, after the game's six
constexpr uint32_t kScreen = 45;   // its sheet's id among the front end's screens, one the game has none for

void Frame(X86Context& ctx, uint32_t holder);  // each frame, for every set of screens
void Press(X86Context& ctx, screens::Key key);
// the arrow over the sheet, in the screen's own 640x448; true over something to click
bool Mouse(X86Context& ctx, float x, float y, const game::MenuMouse& m);

}  // namespace recomp_menu
