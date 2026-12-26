#pragma once
// A game's passes over its own frame, run between its draws on every renderer (ambient occlusion, anti-aliasing). What
// changes the draws themselves is an Extension (ext.h), which only the Direct3D 12 renderer has
#include <dxgiformat.h>

#include <array>
#include <cstdint>
#include <memory>

#include "gpu/state.h"
#include "gpu/target.h"

namespace gpu {

// what a pass reads or draws to, besides the effects' own images, which go by their number from 0
enum : int {
    kFrameNone = -1,
    kFrameColour = -2,  // the colour target
    kFrameCopy = -3,    // a copy of it as it is before the pass
    kFrameDepth = -4,   // the depth target, 1 near and 0 far
};
constexpr uint32_t kFrameImages = 4;      // of the effects' own, at most
constexpr uint32_t kFrameConstants = 64;  // floats

// a full screen pass
struct FramePass {
    const char* hlsl;   // vs and entry; constants at b1, from at t0 to t2, samplers clamped, linear at s0 and point at s1
    const char* entry;  // both strings live as long as the program
    int to = kFrameColour;
    std::array<int, 3> from{kFrameNone, kFrameNone, kFrameNone};
    bool multiply = false;  // the target times the pass's colour, its alpha kept, instead of replaced
    const float* constants = nullptr;
    uint32_t floats = 0;
};

// what a renderer lends the effects, on the render thread
class FrameContext {
public:
    virtual void GuestSize(uint32_t& w, uint32_t& h) const = 0;  // the title's back buffer
    // the effects' own images, all w x h, made again when that changes; false when they can't be made
    virtual bool FrameImages(const DXGI_FORMAT* formats, uint32_t count, uint32_t w, uint32_t h) = 0;
    // depth: null for a pass that does not read it. The next draw binds its targets again
    virtual void RunPass(TargetBase& colour, TargetBase* depth, const FramePass& p) = 0;

protected:
    ~FrameContext() = default;
};

class FrameEffects {
public:
    virtual ~FrameEffects() = default;
    // targets bound for a draw; true when passes ran
    virtual bool Bound(FrameContext&, const State&, TargetBase* /*rt*/, TargetBase* /*ds*/, bool /*pretransformed*/) = 0;
    // before a clear of the state's viewport in the colour target, the depth one or both; null for one never drawn to
    virtual void Clearing(FrameContext&, const State&, TargetBase* /*rt*/, TargetBase* /*ds*/, bool /*colour*/, bool /*depth*/) = 0;
    // before the frame is shown
    virtual void Presenting(FrameContext&, TargetBase&) = 0;
};

inline std::unique_ptr<FrameEffects> g_frame_effects;  // set before the backend is made

}  // namespace gpu
