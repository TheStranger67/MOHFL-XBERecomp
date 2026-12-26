// The DOUBLE DRAW DISTANCE option. Each level has a distance past which nothing is drawn, 95 to 350 in most, and a fog that
// hides where it ends; the option moves both. The landing's (2000) is past all there is in it: its fog is the scene's
// weather, and the ships it covers are plain shapes without a texture.
#include "game/draw_distance.h"

#include "common/options.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kFirstPlayer = 0x19A250;         // 0 out of the levels
constexpr uint32_t kPlayerFar = 0x7C0 + 0x28;       // the level's distance, in the player's camera
constexpr float kWholeLevel = 1000;

}  // namespace

float game::Farther() {
    if (!Opt().double_distance) return 1;
    uint32_t player = kernel::R32(kFirstPlayer);
    return player && screens::F32(player + kPlayerFar) < kWholeLevel ? 2.0f : 1.0f;
}

X86_EXTERN_FUNC(__imp__sub_00042DD0);
// sets a view's fog (this = the fog: where it starts at +0x44, where it hides all at +0x48; the camera), thiscall, ret 4
X86_FUNC(sub_00042DD0) {
    constexpr uint32_t kStart = 0x44, kEnd = 0x48;
    uint32_t fog = ctx.ecx;
    float start = screens::F32(fog + kStart), end = screens::F32(fog + kEnd), farther = game::Farther();
    screens::WF32(fog + kStart, start * farther);
    screens::WF32(fog + kEnd, end * farther);
    __imp__sub_00042DD0(ctx, base);
    screens::WF32(fog + kStart, start);
    screens::WF32(fog + kEnd, end);
}
