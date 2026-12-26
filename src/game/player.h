#pragma once
#include <cstdint>

namespace game {

// the player on the first controller port, as Player::Update (src/game/mouse_aim.cpp) last ran for it; 0 before
uint32_t LocalPlayer();

}  // namespace game
