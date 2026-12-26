#pragma once
#include "game/screen_file.h"

// EXIT GAME? on the main menu (exit_menu.cpp)
namespace exit_menu {

// the question among the main menu's elements, with its YES and NO: after those the file has
constexpr int kQuestion = 37, kYes = kQuestion + 1, kNo = kQuestion + 2;
constexpr uint32_t kChoice = sizeof(screen_file::State);  // in its state: 0 for YES, 1 for NO

// the main menu's file with the question, an empty one when it is not the file known
screen_file::File WithQuestion(const void* data);
void Frame(X86Context& ctx, uint32_t holder);  // each frame, for every set of screens
// a key for a player's screen, with how far a stick is; true when it is the question's
bool Press(X86Context& ctx, uint32_t player, uint32_t key, float value);

}  // namespace exit_menu
