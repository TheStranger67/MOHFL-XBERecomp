// The FIELD OF VIEW option: the view of the world is wider than the game's, or at a wide aspect ratio nearer. The weapon in the hands has a view of its own in
// the game and keeps its size, and a scope brings things as near as before.
#include <algorithm>
#include <cmath>

#include "common/aspect.h"
#include "common/options.h"
#include "game/ads.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

constexpr float kRadians = 3.14159265f / 180.0f;
constexpr uint32_t kFilmCamera = 0x2FBEA0;                // the game's other camera, not a player's
constexpr uint32_t kPlayerCamera = 0x7C0;                 // in a player
constexpr uint32_t kTanX = 0x2C, kTanY = 0x30;            // a camera's, of half its view's width and height
constexpr float kScopeView = 15.0f;                       // degrees from the middle to a side: a scope's view, or nearer

// how many times the game's own the tan of half the view is, for a view of `half` radians from the middle to a side
float Wider(float half) {
    float normal = game::kNormalView * kRadians;
    if (!game::Opt().field_of_view) return 1;
    float asked = float(std::clamp(game::Opt().field_of_view, game::kLeastView, game::kWidestView));
    float whole = std::tan(asked / 2 * kRadians) / std::tan(game::GameView() / 2 * kRadians);
    // what is near stays so: less and less from the normal view to a scope's
    float share = std::clamp((half - kScopeView * kRadians) / (normal - kScopeView * kRadians), 0.0f, 1.0f);
    return 1 + (whole - 1) * share;
}

}  // namespace

namespace game {

float GameView() { return 2 * std::atan(std::tan(kNormalView * kRadians) * std::max(Aspect() / kFourThree, 1.0f)) / kRadians; }

}  // namespace game

X86_EXTERN_FUNC(__imp__sub_00042790);
// a camera's view (this = camera; the angles from its middle to a side and to its top), thiscall, ret 8: each frame for a
// player's. The projection and what is left out of view come from it, then widescreen.cpp widens both.
X86_FUNC(sub_00042790) {
    uint32_t camera = ctx.ecx;
    float half = screens::F32(ctx.esp + 4);
    __imp__sub_00042790(ctx, base);
    if (camera == kFilmCamera) return;
    float wider = game::InScope(camera - kPlayerCamera) ? 1 : Wider(half);
    for (uint32_t tan : {kTanX, kTanY}) screens::WF32(camera + tan, screens::F32(camera + tan) * wider);
}
