#pragma once
#include <cstdint>
#include <string>

struct X86Context;

namespace game {

// the keys for each weapon and the wheel in a scope, after an update of the player at the keyboard; dt in frames of
// 1/60 s
void UpdateWeaponKeys(X86Context& ctx, uint32_t player, float dt);
std::string DescribeWeapons(uint32_t player);  // for tests

}  // namespace game
