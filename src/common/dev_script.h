#pragma once
#include <cstdint>

// Input from a file instead of the player, for testing without touching the PC's keyboard and mouse (dev_script.cpp)
namespace game::script {

bool On();                // MOHFL_SCRIPT names a file
bool Down(int vk);        // a key the script holds
void Start();             // GameInfo::init

}  // namespace game::script
