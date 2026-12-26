#pragma once
#include <cstdint>

namespace game {

// gives the sticks' look rates (the addresses of two floats) the game's slower look while aiming, for a player who walks
void SlowWalkLook(uint32_t player, uint32_t pitch_rate, uint32_t yaw_rate);

}  // namespace game
