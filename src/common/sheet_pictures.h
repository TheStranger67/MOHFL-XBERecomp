#pragma once
#include <cstdint>
#include <vector>

// What the RECOMP SETTINGS item and its sheet show (src/game/recomp_menu.cpp), painted into the parts of two of the
// game's menu pictures that no screen uses: both are 640 by 448 of a 1024 by 512 texture. They go the way of the button
// prompts' pictures, GameInfo::stand_in.
namespace game {

namespace sheet {

struct Cut {
    float x, y, w, h;
};
constexpr float kWidth = 1024, kHeight = 512;  // the textures'

// where a part is on the picture's own 640 by 448, and where it was painted
struct Part {
    float x, y;
    Cut cut;
};
// the Options screen's desk: the paper on the wall lit, and the sign with the item's name
constexpr Part kPaper{286, 0, {656, 8, 84, 90}}, kSign{79, 23, {656, 112, 176, 112}};
// the BONUS list's paper: its heading replaced, and clean where its boxes are
constexpr Part kHeading{78, 40, {652, 8, 250, 40}}, kColumns{400, 62, {652, 56, 140, 316}};
// drawn for the sheet, squares
constexpr float kMark = 48;
constexpr Cut MarkAt(int i) { return {816 + float(i % 3) * 56, 64 + float(i / 3) * 56, kMark, kMark}; }
constexpr Cut kBox = MarkAt(0), kLeftMark = MarkAt(1), kRightMark = MarkAt(2), kUpMark = MarkAt(3), kDownMark = MarkAt(4),
              kRule = MarkAt(5);

}  // namespace sheet

// the render thread's: the picture's name for one of the two textures, 0 for any other
uint64_t SheetPicture(uint64_t key);
bool DrawSheet(uint64_t name, uint32_t width, uint32_t height, std::vector<uint32_t>& bgra);

}  // namespace game
