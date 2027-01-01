#pragma once
#include <cstdint>

#include "core/input.h"

// Who plays on which of the console's ports (controllers.cpp).
namespace game {

// The pad of whoever plays on a port, but for the keyboard and mouse: true when they are there, or are looking for a
// place there. Somebody without one gets one by pressing A or Start on the players' screen, if `listens`: not while the
// settings panel has the input.
bool TakePort(int port, input::Pad& pad, bool listens);
void TakeKeys(int port, input::Pad& keys);  // the same for the keyboard's pad, when TakePort said true
bool PollsController();  // the poll is TakePort's own, of the controller plugged in there
void Rumble(int port, uint16_t& left, uint16_t& right);  // GameInfo::rumble
void MergePad(input::Pad& pad, const input::Pad& with);  // both play; the second one's sticks are first, where pushed

int KeyboardPort();  // the port of the keyboard and mouse, -1 while they have none

// src/game/multiplayer.cpp
enum class Stage { Single, Joining, Multiplayer };  // Joining: the screen the players come in on
Stage GameStage();
bool AsksToJoin(int port);  // that screen's card for the port waits for somebody to press A

}  // namespace game
