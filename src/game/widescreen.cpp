// The game draws for a 4:3 TV and the runtime shows its frame at the aspect ratio option's shape. Wider than 4:3:
// - the 3D view sees wider, its height of view kept;
// - the 2D is drawn narrower so that it is not stretched: in play the HUD's parts at the sides of the screen keep
//   to them and the rest stays in the middle, while what covers the whole screen (fades, tints) still does, and what
//   is as tall as the screen (the scope's circle and its sides) stays in the middle stretched out to the sides; out of
//   play, menus, movies and loading screens are a 4:3 picture in the middle, or one stretched up to 16:9 (the FILL
//   ratios), and only what lies over the screen translucent (the pause screen's shade) still covers it.
// It also leaves a margin around all it draws in 2D but the largest pictures, for the edges a TV did not show. In play that
// keeps the HUD off the sides, but it put a black border around the menus: they are drawn without it.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <tuple>

#include "app/app.h"
#include "common/aspect.h"
#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "common/options.h"
#include "core/log.h"
#include "game/draw_distance.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

constexpr float kSide = 0.35f;     // a HUD part that lies within this share of the width from a side keeps to it
constexpr float kStart = 0.12f, kOff = 0.05f;  // or one that starts this near to it, its middle this far off the screen's
constexpr float kEdgeSlack = 1.0f;  // pixels: a draw this close to both sides covers the screen
constexpr uint32_t kDiffuse = 16;   // the 2D formats' (XYZRHW, DIFFUSE, TEX1) colour, B G R A
constexpr int kOpaque = 255;

float F32(uint32_t addr) {
    float f;
    std::memcpy(&f, kernel::HostPtr(addr), sizeof(f));
    return f;
}
void SetF32(uint32_t addr, float f) { std::memcpy(kernel::HostPtr(addr), &f, sizeof(f)); }

// The margin: what the game set, and whether it is left out. It is from the start, for the films before the first menu.
constexpr size_t kMarginFloats = 4;  // the scale for x and y, then the margin itself
float g_margin[kMarginFloats] = {1, 1, 0, 0};
bool g_fill = true;

void SetMargin(bool fill) {
    constexpr float kNone[kMarginFloats] = {1, 1, 0, 0};
    static_assert(screens::kMargin == screens::kMarginScale + 2 * sizeof(float));
    if (game::script::On() && fill != g_fill) LOGR("margin: %s", fill ? "none" : "the game's");
    g_fill = fill;
    std::memcpy(kernel::HostPtr(screens::kMarginScale), fill ? kNone : g_margin, sizeof(g_margin));
}

// The loader's own thread draws while a level loads: the screen as it was, a copy of the whole frame, and the loading
// picture that fades in over it.
thread_local bool t_loader = false;  // on that thread, or in the routine for the picture between a mission and the menus
thread_local bool t_fading = false;  // the picture still lets the old screen through
thread_local bool t_frozen = false;  // the old screen's copy is the next thing it draws

// for tests: each kind of 2D draw, by its extent, once a few seconds
void Trace(float lo, float hi, float top, float bottom, uint32_t count, bool textured, bool play, float anchor, int alpha) {
    static std::set<std::tuple<int, int, int, int, bool, bool>> seen;
    static uint64_t window = 0;
    constexpr uint64_t kWindowMs = 3000;
    constexpr size_t kMaxLines = 40;
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch());
    uint64_t now = uint64_t(ms.count()) / kWindowMs;
    if (now != window) {
        window = now;
        seen.clear();
    }
    auto key = std::make_tuple(int(lo), int(hi), int(top), int(bottom) * 256 + alpha, textured, play);
    if (seen.size() >= kMaxLines || !seen.insert(key).second) return;
    LOGR("2d: x %.0f-%.0f y %.0f-%.0f vertices %u %s %s alpha %d anchor %.1f", lo, hi, top, bottom, count,
         textured ? "textured" : "plain", play ? "play" : "menu", alpha, anchor);
}

}  // namespace

namespace game {

float Aspect() {
    uint32_t i = Opt().aspect;
    const AspectChoice& choice = kAspects[i < kAspectCount ? i : 0];
    if (choice.most > 0) {
        app::Mode out = app::CachedOutput();
        float shape = out.height ? float(out.width) / float(out.height) : 0;
        if (shape > choice.least && shape < choice.most) return shape;
    }
    return choice.ratio;
}

float MenuShape() {
    uint32_t i = Opt().aspect;
    return g_fill || t_loader ? std::min(kAspects[i < kAspectCount ? i : 0].menus, Aspect()) : kFourThree;
}

uint32_t ScreenDraw(uint8_t* vertices, uint32_t count, uint32_t stride, uint32_t width, uint32_t height, bool textured) {
    float n = Narrow();
    if (n >= 1 || !count || stride < 8 || !width) return 0;
    float w = float(width), h = float(height);
    float lo = INFINITY, hi = -INFINITY, top = INFINITY, bottom = -INFINITY;
    for (uint32_t i = 0; i < count; i++) {
        float xy[2];
        std::memcpy(xy, vertices + size_t(i) * stride, sizeof(xy));
        lo = std::min(lo, xy[0]);
        hi = std::max(hi, xy[0]);
        top = std::min(top, xy[1]);
        bottom = std::max(bottom, xy[1]);
    }
    bool play = InPlay() && !t_loader && !screens::R8(screens::kPaused);
    bool whole = lo <= kEdgeSlack && hi >= w - kEdgeSlack;
    if (t_frozen && whole) {
        t_frozen = false;
        return 0;
    }
    // pieces of one picture over the view, a 4:3 one in the middle: the points on the screen's sides keep to them
    bool tall = play && height && top <= kEdgeSlack && bottom >= h - kEdgeSlack;
    float anchor = 0.5f;
    // a line of text that starts at a side goes with the shorter ones above and below it; one in the middle, however
    // long, has as much room on both sides
    float middle = (lo + hi) / 2 / w;
    if (play && !tall && (hi <= w * kSide || (lo <= w * kStart && middle < 0.5f - kOff))) anchor = 0;
    else if (play && !tall && (lo >= w * (1 - kSide) || (hi >= w * (1 - kStart) && middle > 0.5f + kOff))) anchor = 1;
    // the least vertex alpha, when the format has the diffuse colour after the position
    int alpha = -1;
    if (stride >= kDiffuse + 4)
        for (uint32_t i = 0; i < count; i++) alpha = std::min<int>(alpha < 0 ? 255 : alpha, vertices[size_t(i) * stride + kDiffuse + 3]);
    bool over = whole && (play || (!g_fill && !t_loader && alpha >= 0 && alpha < kOpaque));
    if (script::On()) Trace(lo, hi, top, bottom, count, textured, play, over ? -1 : anchor, alpha);
    if (over) return 0;
    if (!play) n = MenuShape() / Aspect();
    float shift = anchor * w * (1 - n);
    for (uint32_t i = 0; i < count; i++) {
        uint8_t* x = vertices + size_t(i) * stride;
        float v;
        std::memcpy(&v, x, sizeof(v));
        if (tall && (v <= kEdgeSlack || v >= w - kEdgeSlack)) continue;
        v = v * n + shift;
        std::memcpy(x, &v, sizeof(v));
    }
    // The game never clears the frame for a picture that covers it. Beside the narrower one would stay what the buffer had:
    // the same picture as wide as it was before the ratio was changed. Rounded up: the picture is drawn over it.
    return whole && !t_fading ? uint32_t(std::ceil(shift)) : 0;
}

}  // namespace game

// The pause screen lies over the game and keeps its margin. Its set has the first mission's introduction too, which is a
// screen like the front end's.
void screens::MarginOnScreen(uint32_t holder) {
    uint32_t entry = Current(holder);
    if (!entry || game::InPlay()) return;
    bool fill = holder != kPauseHolder || R16(entry + 2) != kPauseId;
    if (fill != g_fill) SetMargin(fill);
}
void screens::MarginInPlay() {
    if (g_fill) SetMargin(false);
}

X86_EXTERN_FUNC(__imp__sub_0009AA50);
// the margin for a new display mode (this = the graphics, 0x2EAA00), thiscall
X86_FUNC(sub_0009AA50) {
    __imp__sub_0009AA50(ctx, base);
    std::memcpy(g_margin, kernel::HostPtr(screens::kMarginScale), sizeof(g_margin));
    SetMargin(g_fill);
}

namespace {
using Viewport = std::array<uint32_t, 6>;  // x, y, width, height, and the depth's range
constexpr uint32_t kGetViewport = 0xDF800, kSetViewport = 0xDFFB0;

void CallViewport(X86Context& ctx, uint32_t function, Viewport& v) {
    ctx.esp -= sizeof(v);
    uint32_t at = ctx.esp;
    std::memcpy(kernel::HostPtr(at), v.data(), sizeof(v));
    kernel::CallGuest(ctx, function, {at});
    std::memcpy(v.data(), kernel::HostPtr(at), sizeof(v));
    ctx.esp += sizeof(v);
}
}  // namespace

X86_EXTERN_FUNC(__imp__sub_000A7930);
X86_EXTERN_FUNC(__imp__sub_000A7AB0);
X86_EXTERN_FUNC(__imp__sub_000A8A30);
// the loading pictures, which take their place with the margin there is: the module's, the one on the way back to the
// menus (drawn once, here) and a level's
X86_FUNC(sub_000A7930) {
    SetMargin(true);
    __imp__sub_000A7930(ctx, base);
}
X86_FUNC(sub_000A7AB0) {
    SetMargin(true);
    t_loader = true;
    __imp__sub_000A7AB0(ctx, base);
    t_loader = false;
}
X86_FUNC(sub_000A8A30) {
    SetMargin(true);
    __imp__sub_000A8A30(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0009C180);
// the loader's thread (its picture), stdcall; it ends the thread instead of returning
X86_FUNC(sub_0009C180) {
    t_loader = true;
    __imp__sub_0009C180(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0009C0C0);
// a frame of the loader's (this = its picture, how much of it shows at +0x31C, the old screen's copy at +0x260; the seconds
// since the last frame), thiscall, ret 4: the old screen first, for as long as the picture does not show in full
X86_FUNC(sub_0009C0C0) {
    double shows = double(F32(ctx.ecx + 0x31C)) + double(F32(ctx.esp + 4));
    t_fading = t_frozen = shows <= 1 && kernel::R32(ctx.ecx + 0x260);
    __imp__sub_0009C0C0(ctx, base);
    t_fading = t_frozen = false;
}

X86_EXTERN_FUNC(__imp__sub_0009C250);
// the medal that turns in the corner while a level loads (this = the loader's picture; the seconds since the last frame),
// thiscall, ret 4: it takes its place from the viewport, given the loading picture's in the middle
X86_FUNC(sub_0009C250) {
    float n = game::MenuShape() / game::Aspect();
    uint32_t self = ctx.ecx;
    Viewport whole{};
    if (n < 1) {
        CallViewport(ctx, kGetViewport, whole);
        Viewport middle = whole;
        middle[2] = uint32_t(std::lround(float(whole[2]) * n));
        middle[0] += (whole[2] - middle[2]) / 2;
        CallViewport(ctx, kSetViewport, middle);
        ctx.ecx = self;
    }
    __imp__sub_0009C250(ctx, base);
    if (n < 1) CallViewport(ctx, kSetViewport, whole);
}

X86_EXTERN_FUNC(__imp__sub_00053A80);
// a perspective (this = matrix; tan of half the view's width, of half its height; near, far), thiscall, ret 16: the
// game gives the width a 4:3 screen's
X86_FUNC(sub_00053A80) {
    float wider = game::Aspect() / game::kFourThree;
    if (wider > 1) SetF32(ctx.esp + 4, F32(ctx.esp + 4) * wider);
    SetF32(ctx.esp + 16, F32(ctx.esp + 16) * game::Farther());
    __imp__sub_00053A80(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_00042A80);
// a camera's view planes for culling (this = planes; the camera, which has how far it sees at +0x28 and the tan of half
// its view's width at +0x2C, and two unused), thiscall, ret 12: from the wider and farther view the projection has, or
// what is seen past a 4:3 screen's sides is left out
X86_FUNC(sub_00042A80) {
    float wider = game::Aspect() / game::kFourThree;
    uint32_t camera = kernel::R32(ctx.esp + 4), far_plane = camera + 0x28, tan_x = camera + 0x2C;
    float was_far = F32(far_plane), was = F32(tan_x);
    SetF32(far_plane, was_far * game::Farther());
    if (wider > 1) SetF32(tan_x, was * wider);
    __imp__sub_00042A80(ctx, base);
    SetF32(far_plane, was_far);
    SetF32(tan_x, was);
}

X86_EXTERN_FUNC(__imp__sub_00065E70);
// puts the sky, a cube around the camera, among what is drawn (the scene), thiscall, ret 4: the game leaves out the sides
// that face away from where the camera looks, which show at the edges of a wide view
X86_FUNC(sub_00065E70) {
    constexpr uint32_t kSides = 0x1B8E90, kSideSize = 0x28, kShown = 0x24, kQueue = 0x1B8E80, kAdd = 0x71A00;
    uint32_t sky = ctx.ecx;
    __imp__sub_00065E70(ctx, base);
    for (uint32_t side = kSides; side < kSides + 6 * kSideSize; side += kSideSize) {
        auto* shown = static_cast<uint8_t*>(kernel::HostPtr(side + kShown));
        if (*shown) continue;
        *shown = 1;
        ctx.ecx = kernel::R32(kQueue);
        kernel::CallGuest(ctx, kAdd, {side, sky});
    }
}
