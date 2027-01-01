#pragma once
#include <cstdint>

// The split screen multiplayer (multiplayer.cpp): 2 to 4 players, each with a view of its own.
namespace multiplayer {

// a frame of a set of screens, the front end's or the pause screen's, which runs in play too
void Frame(uint32_t holder);

bool InMatch();  // the level that is loaded, or loads, is a match
// the pause screen's CONTINUE and QUIT are up in the quarter of the screen of who paused, as with 3 or 4 players; its
// question is in the middle of the whole
bool PauseInQuarter();

}  // namespace multiplayer
