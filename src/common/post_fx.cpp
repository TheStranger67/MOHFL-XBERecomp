// The ANTI-ALIASING and AMBIENT OCCLUSION options: passes over the game's frame between its own draws, on
// every renderer (the SDK's gpu/frame_fx.h). The game draws a view in one order: what writes depth (the world, then
// people), what is translucent, then it clears the depth and draws the weapon in hand, then the 2D (HUD, text). So
// ambient occlusion shades the first before anything translucent is over it, which leaves the weapon and the HUD
// alone, and FXAA runs before the first 2D draw, which leaves the text sharp. SSAA draws the frame twice as wide and as
// high, and has FXAA over that as well.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "gpu/frame_fx.h"

#include "app/app.h"
#include "common/options.h"
#include "common/post_fx.h"
#include "common/post_fx_hlsl.h"
#include "core/log.h"

namespace game {

namespace {

// ambient occlusion's images: distances, then the open share and its smoothing in turns
enum : int { kDistance, kOpen, kSmoothed };
constexpr DXGI_FORMAT kImages[] = {DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM};

// one level of the effect
struct AoLevel {
    float size;  // of the shown frame's
    float directions, steps;
};
constexpr AoLevel kAoLevels[] = {{}, {0.5f, 3, 4}, {1, 4, 6}};
constexpr float kAoRadius = 1, kAoStrength = 1.6f;  // in the game's metres; a power
constexpr float kAoDarkening = 0.8f;                 // the share kept of what that darkens

// how the game projects a view, from a world draw's matrix: clip x and y are the view's times these, clip z is
// w * depth_w + depth_1
struct Projection {
    float x = 0, y = 0, depth_w = 0, depth_1 = 0;
};

float Dot3(const std::array<float, 4>& a, const std::array<float, 4>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// c0 to c3 hold model to clip in rows. The model may be scaled, the same each way; false for any other matrix
bool ReadProjection(const gpu::State& s, Projection& p) {
    constexpr size_t kC0 = 96;
    const auto &x = s.vsc[kC0], &y = s.vsc[kC0 + 1], &z = s.vsc[kC0 + 2], &w = s.vsc[kC0 + 3];
    float ww = Dot3(w, w);
    if (!(ww > 1e-8f)) return false;
    p.depth_w = Dot3(z, w) / ww;
    p.depth_1 = z[3] - p.depth_w * w[3];
    p.x = std::sqrt(Dot3(x, x) / ww);
    p.y = std::sqrt(Dot3(y, y) / ww);
    constexpr float kSlack = 1e-3f;
    bool square = std::fabs(Dot3(x, w)) < kSlack * ww * p.x && std::fabs(Dot3(y, w)) < kSlack * ww * p.y &&
                  std::fabs(Dot3(z, z) - p.depth_w * p.depth_w * ww) < kSlack * ww;
    return square && p.depth_w > 1 && p.depth_1 < 0 && p.x > 0.1f && p.y > 0.1f;
}

bool WritesDepth(const gpu::State& s) { return s.rs[gpu::kRsZEnable] && s.simple[gpu::kMZWriteEnable / 4]; }

class PostFx final : public gpu::FrameEffects {
public:
    bool Bound(gpu::FrameContext& c, const gpu::State& s, gpu::TargetBase* rt, gpu::TargetBase* ds, bool screen) override {
        if (!On() || !rt || !Frame(c, *rt)) return false;
        bool ran = false;
        View& v = ViewOf(s.viewport);
        bool solid = !screen && ds && WritesDepth(s);  // soldiers blend too, at full alpha
        if (solid && !v.cleared) {
            v.solid = true;
            if (!v.projected && (s.vs_handle & 1) && ReadProjection(s, v.projection)) {
                v.projected = true;
                ReadFog(s, v);
            }
        } else if (!solid && ds && Shadeable(v)) {
            Shade(c, v, *rt, *ds);
            ran = true;
        }
        if (screen && Fxaa()) {
            for (View& o : views_) {
                // the weapon is still to come where the last frame cleared the depth for it
                if (!o.solid || o.smoothed || (!o.cleared && weapon_)) continue;
                Smooth(c, o, *rt);
                ran = true;
            }
        }
        return ran;
    }

    void Clearing(gpu::FrameContext& c, const gpu::State& s, gpu::TargetBase* rt, gpu::TargetBase* ds, bool colour,
                  bool depth) override {
        if (!On() || !depth || !rt || !ds || !Frame(c, *rt)) return;
        for (View& v : views_) {
            if (!v.solid || !Overlap(v.at, s.viewport)) continue;
            if (!colour && Shadeable(v)) Shade(c, v, *rt, *ds);
            if (colour) v = View{.at = v.at};  // another scene
            else v.cleared = true;
        }
    }

    void Presenting(gpu::FrameContext& c, gpu::TargetBase& frame) override {
        if (Fxaa() && Frame(c, frame))
            for (View& v : views_)
                if (v.solid && !v.smoothed) Smooth(c, v, frame);
        weapon_ = std::any_of(views_.begin(), views_.end(), [](const View& v) { return v.cleared; });
        views_.clear();
    }

private:
    // a part of the frame the game draws a scene in: all of it, or a player's in split screen
    struct View {
        gpu::Viewport at;
        bool solid = false;      // something solid was drawn
        bool projected = false;  // projection and fog are known
        bool shaded = false;     // ambient occlusion is in
        bool cleared = false;    // its depth is the weapon's now
        bool smoothed = false;   // FXAA is in
        Projection projection;
        float fog[4] = {};
    };

    // over a supersampled frame as well; MSAA alone leaves the textures as sharp as they are
    static bool Fxaa() { return Opt().anti_aliasing == kFxaa || Opt().anti_aliasing == kSsaa; }
    static bool On() { return Fxaa() || Opt().ambient_occlusion; }
    static bool Shadeable(const View& v) {
        return Opt().ambient_occlusion && v.solid && v.projected && !v.shaded && !v.cleared;
    }
    static bool Frame(const gpu::FrameContext& c, const gpu::TargetBase& rt) {
        uint32_t w, h;
        c.GuestSize(w, h);
        return rt.gw == w && rt.gh == h;
    }
    static bool Overlap(const gpu::Viewport& a, const gpu::Viewport& b) {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    }

    View& ViewOf(const gpu::Viewport& at) {
        for (View& v : views_)
            if (v.at.x == at.x && v.at.y == at.y && v.at.w == at.w && v.at.h == at.h) return v;
        views_.push_back({.at = at});
        return views_.back();
    }

    static void ReadFog(const gpu::State& s, View& v) {
        if (!s.rs[gpu::kRsFogEnable]) return;
        for (int i = 0; i < 3; i++) std::memcpy(&v.fog[i], &s.rs[gpu::kRsFogStart + size_t(i)], sizeof(float));
        v.fog[3] = float(s.rs[gpu::kRsFogTableMode]);
    }

    // the view's rectangle in the target's uv
    static void Rect(const View& v, const gpu::TargetBase& t, float out[4]) {
        out[0] = float(v.at.x) / t.gw;
        out[1] = float(v.at.y) / t.gh;
        out[2] = float(v.at.x + v.at.w) / t.gw;
        out[3] = float(v.at.y + v.at.h) / t.gh;
    }

    static void Smooth(gpu::FrameContext& c, View& v, gpu::TargetBase& rt) {
        v.smoothed = true;
        float rect[4];
        Rect(v, rt, rect);
        c.RunPass(rt, nullptr, {.hlsl = kFxaaHlsl, .entry = "psmain", .from = {gpu::kFrameCopy, gpu::kFrameNone, gpu::kFrameNone},
                                .constants = rect, .floats = 4});
    }

    void Shade(gpu::FrameContext& c, View& v, gpu::TargetBase& rt, gpu::TargetBase& ds) {
        v.shaded = true;
        const AoLevel& level = kAoLevels[std::min<size_t>(Opt().ambient_occlusion, std::size(kAoLevels) - 1)];
        // no finer than the shown frame, whatever the render resolution
        app::Mode out = app::Output();
        float shown = std::min(float(out.width), out.height * app::FrameAspect());
        float size = std::min(1.0f, shown / rt.w) * level.size;
        uint32_t w = std::max(1u, uint32_t(std::lround(rt.w * size))), h = std::max(1u, uint32_t(std::lround(rt.h * size)));
        bool made = c.FrameImages(kImages, uint32_t(std::size(kImages)), w, h);
        if (w != w_ || h != h_) {
            w_ = w;
            h_ = h;
            if (made) LOGI("post fx: ambient occlusion at %ux%u", w, h);
            else LOGE("post fx: no %ux%u images for ambient occlusion", w, h);
        }
        if (!made) return;

        struct {
            float proj[4], rect[4], size[4], look[4], fog[4], along[4];
        } p{};
        static_assert(sizeof(p) == 24 * sizeof(float));
        const Projection& j = v.projection;
        // the depth is 1 - z / w, reversed
        p.proj[0] = j.x;
        p.proj[1] = j.y;
        p.proj[2] = j.depth_w - 1;
        p.proj[3] = -j.depth_1;
        Rect(v, rt, p.rect);
        p.size[0] = float(w);
        p.size[1] = float(h);
        p.size[2] = 1.0f / w;
        p.size[3] = 1.0f / h;
        p.look[0] = kAoRadius;
        p.look[1] = kAoStrength;
        p.look[2] = level.directions;
        p.look[3] = level.steps;
        std::copy(std::begin(v.fog), std::end(v.fog), p.fog);
        p.along[2] = kAoDarkening;

        auto run = [&](const char* entry, int to, std::array<int, 3> from) {
            c.RunPass(rt, &ds, {.hlsl = kAoHlsl, .entry = entry, .to = to, .from = from, .multiply = to == gpu::kFrameColour,
                                .constants = p.proj, .floats = sizeof(p) / sizeof(float)});
        };
        run("distances", kDistance, {gpu::kFrameDepth, gpu::kFrameNone, gpu::kFrameNone});
        run("occlusion", kOpen, {kDistance, gpu::kFrameNone, gpu::kFrameNone});
        p.along[0] = p.size[2];
        run("smooth", kSmoothed, {kOpen, kDistance, gpu::kFrameNone});
        p.along[0] = 0;
        p.along[1] = p.size[3];
        run("smooth", kOpen, {kSmoothed, kDistance, gpu::kFrameNone});
        run("apply", gpu::kFrameColour, {gpu::kFrameDepth, kOpen, kDistance});
    }

    std::vector<View> views_;  // this frame's
    bool weapon_ = false;      // the last frame cleared the depth for a weapon
    uint32_t w_ = 0, h_ = 0;   // the images', as last logged
};

}  // namespace

void StartPostFx() { gpu::g_frame_effects = std::make_unique<PostFx>(); }

float Supersample() { return Opt().anti_aliasing == kSsaa ? 2.0f : 1.0f; }

uint32_t Msaa() {
    uint32_t aa = Opt().anti_aliasing;
    return aa >= kMsaa2 && aa <= kMsaa8 ? 2u << (aa - kMsaa2) : 0;
}

}  // namespace game
