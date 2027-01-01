#pragma once
#include <cstdint>

namespace game {

// the player on a controller port, as Player::Update (src/game/mouse_aim.cpp) last ran for it; 0 before
constexpr int kPlayerPorts = 4;
uint32_t PlayerOn(int port);
uint32_t LocalPlayer();  // the one at the keyboard and mouse, 0 for none

// a player last ran while looking through a scope: any of them, in multiplayer
bool AnyInScope();

}  // namespace game
