#pragma once
#include <cstdint>

namespace game {

// moves the player's weapon in hand towards the sights or back to the hip, once for each update of the player (dt: 1 is
// a sixtieth of a second)
void UpdateAds(uint32_t player, float dt);
// true from when the player's weapon leaves the hip for the sights until it is back
bool SightsUp(uint32_t player);
// the player looks through a scoped rifle's scope
bool InScope(uint32_t player);

}  // namespace game
