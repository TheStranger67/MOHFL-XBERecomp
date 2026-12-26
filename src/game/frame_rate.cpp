// Frame rates above 60. The game moves everything by the frame's time step (0x1562CC, in 60ths of a second), but counts
// that step in whole vertical blanks and waits for one before each frame, so it never draws more than 60 a second.
// With MAX FRAME RATE above 60 the wait is left out, app::Pace holds the rate, and the step is the time that went by, a
// fraction. At 60 and below nothing here changes anything.
//
// Its main loop (0xA8E97) calls 0xA9690 each frame, which waits for the blank and swaps, and then 0xA96C0, which gives
// the blanks since the last frame; the step is their count times a scale (0x2EAAF0, 1 on an NTSC console). The scale
// becomes the step here and the count 1.
//
// What the game does by the frame and not by the step goes by the same time as at 60 frames a second:
// - times in whole numbers, which cut a step under 1 to 0: the mission's clock, menus, fades and the HUD;
// - the scripts' clock, a float too coarse to add small parts of a tick to exactly;
// - the frame number as seconds, for the menus;
// - the frame after a shot in which a weapon does not count towards the next one;
// - the player's jump (the first frame moves at the full take-off speed), steering in the air, and slowing down on a
//   slope too steep to walk on and on a ladder;
// - the shaking of the view, a random turn each frame;
// - the view's kick from a shot or a hit, all of it in one frame;
// - the turning of planes and vehicles on their way to a place;
// - how near a plane, a vehicle or a soldier has to come to the end of its path to have arrived;
// - soldiers' faces, and their heads turning to the player;
// - how fast a target moves, by which soldiers miss it;
// - the compass, pulled to where it points and slowed down in each frame.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "app/app.h"
#include "cpu/x86_ops.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kNormalCap = 60;
constexpr double kTick = 16667e-6;  // seconds, the runtime's vertical blank

constexpr uint32_t kWaitForBlank = 0x1565F4;
constexpr uint32_t kStepScale = 0x2EAAF0;                    // float
constexpr uint32_t kBlanks = 0x2EAA84, kLastBlanks = 0x2EAA88;  // the count now, and at the last frame
constexpr uint32_t kGameBlanks = 0x2FC2E0;                   // the blanks of all frames
constexpr uint32_t kLoadingFrame = 0x458C0;                  // cdecl (float blanks): the loading screen's movement
constexpr uint32_t kFrameNumber = 0x2FA32C;
constexpr float kGravity = 0.00545535f;                      // 0x1359EC, a tick's
constexpr double kCompassLeft = 0.95;                        // 0x12D994, of the needle's speed after a tick
// player
constexpr uint32_t kSideways = 0x90, kForward = 0x94;        // the speed asked for
constexpr uint32_t kSlideSpeed = 0x748;                      // what is left of it on a steep slope, each frame's part
constexpr double kLadderSpeed = 0.5;                         // and forward on a ladder
constexpr uint32_t kViewKick = 0x550;                        // how far the view is still to jump up
// planes and vehicles on their way to a place: radians a tick, and how fast that grows
constexpr uint32_t kTurn = 0x15C, kPitch = 0x160, kMostTurn = 0x164, kTurnMore = 0x168;
// soldiers
constexpr uint32_t kMoved = 0xD0;                            // of their thinking: the last frame's movement, a vector
constexpr uint32_t kLookTicks = 0x46B4;                      // the ticks to turn the head to the player, or back

float F32(uint32_t addr) {
    float f;
    std::memcpy(&f, kernel::HostPtr(addr), sizeof(f));
    return f;
}
void SetF32(uint32_t addr, float f) { std::memcpy(kernel::HostPtr(addr), &f, sizeof(f)); }
void ScaleF32(uint32_t addr, double by) { SetF32(addr, float(F32(addr) * by)); }

bool g_fast = false;
float g_scale = 1.0f;   // the game's own
float g_step = 1.0f;    // of the frame being made, in ticks
uint32_t g_whole = 1;   // and in whole ticks: over many frames as many as the steps add up to
double g_part = 0;      // what the whole ones still lack
double g_ahead = 0;     // ticks that went by less frames numbered

// The time a frame takes, evened out: the steps add up to the time that went by, but one frame's few microseconds more
// or less do not show as a jerk.
class Clock {
public:
    void Restart() {
        last_ = clock::now();
        mean_ = 0;
        behind_ = 0;
    }
    double Step() {
        auto now = clock::now();
        double real = std::chrono::duration<double>(now - last_).count() / kTick;
        last_ = now;
        real = std::max(real, kLeast);
        // the first frame, or a hitch: the time as it is
        if (mean_ == 0 || (real > 2.5 * mean_ && real > mean_ + 0.5)) {
            if (mean_ == 0) mean_ = std::min(real, 1.0);
            double step = std::max(real + behind_, kLeast);
            behind_ = 0;
            return step;
        }
        mean_ += (real - mean_) * 0.08;
        behind_ += real;
        double step = std::clamp(mean_ + (behind_ - mean_) * 0.1, mean_ * 0.5, mean_ * 2);
        behind_ -= step;
        return step;
    }

private:
    using clock = std::chrono::steady_clock;
    static constexpr double kLeast = 0.03;  // the world's smallest step is 1/64
    clock::time_point last_ = clock::now();
    double mean_ = 0;
    double behind_ = 0;  // time gone by that no step has had
};
Clock g_clock;

bool Fast() {
    uint32_t cap = app::FpsCap();
    return !cap || cap > kNormalCap;
}

// a rate for each tick, over the step
double PerStep(double part) { return std::pow(part, g_step); }
// what a frame at 60 would have that this one lacks, for a step the game may have slowed down
float Rest(float dt) { return g_fast && g_step > 0 ? dt / g_step - dt : 0.0f; }

}  // namespace

X86_EXTERN_FUNC(__imp__sub_000A9690);
// the end of a frame: waits for the vertical blank and swaps
X86_FUNC(sub_000A9690) {
    // the frame just made, for the times taken from the frame number
    static uint32_t numbered = kernel::R32(kFrameNumber);
    uint32_t number = kernel::R32(kFrameNumber), made = number - numbered;
    numbered = number;
    if (g_fast && made == 1) g_ahead += g_step - 1.0;

    if (bool fast = Fast(); fast != g_fast) {
        if (fast) g_scale = F32(kStepScale);
        else SetF32(kStepScale, g_scale);
        g_fast = fast;
        g_part = 0;
        g_step = 1.0f;
        g_whole = 1;
        g_clock.Restart();
    }
    if (!g_fast) {
        __imp__sub_000A9690(ctx, base);
        return;
    }
    uint32_t wait = kernel::R32(kWaitForBlank);
    kernel::W32(kWaitForBlank, 0);
    __imp__sub_000A9690(ctx, base);
    kernel::W32(kWaitForBlank, wait);
    g_step = float(g_clock.Step());
    g_part += g_step;
    g_whole = uint32_t(g_part + 1e-4);
    g_part -= g_whole;
    SetF32(kStepScale, g_step);
}

X86_EXTERN_FUNC(__imp__sub_000A96C0);
// the vertical blanks since the last frame
X86_FUNC(sub_000A96C0) {
    if (!g_fast) {
        __imp__sub_000A96C0(ctx, base);
        return;
    }
    kernel::W32(kLastBlanks, kernel::R32(kBlanks));
    kernel::W32(kGameBlanks, kernel::R32(kGameBlanks) + g_whole);
    uint32_t step;
    std::memcpy(&step, &g_step, sizeof(step));
    kernel::CallGuest(ctx, kLoadingFrame, {step});
    ctx.eax = 1;
    ctx.esp += 4;
}

X86_EXTERN_FUNC(__imp__sub_0009AC40);
// a float cut to a whole number (st0), popped. These callers cut the frame's step.
X86_FUNC(sub_0009AC40) {
    if (g_fast) {
        double value = X87_ST(0), step = g_step;
        bool cuts_step = false;
        switch (kernel::R32(ctx.esp)) {
            case 0x5DDB5:  // rounded: the sound of a landing
                step += 0.5;
                [[fallthrough]];
            case 0xA80E4:  // menus
            case 0xA8474:  // the mission's clock
            case 0xA854E:  // fades, the pause screen, the HUD
            case 0x74C3B:  // how long two things pass through each other
            case 0x6EC6E:  // things thrown
            case 0x6DE04:  // soldiers
            case 0x61E64:  // the player
            case 0x432A5:  // the light and colour of effects, by the frame of their own animation
                cuts_step = std::fabs(value - step) < 1e-5;
        }
        if (cuts_step) X87_ST(0) = g_whole;
    }
    __imp__sub_0009AC40(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0002F120);
// runs the scripts' events that are due, cdecl (float step). The clock is a float: some minutes into a mission it is too
// coarse for small parts of a tick, each of them is rounded, and it would run about a percent fast or slow. So it only
// gets whole ticks, as at 60, and the events are looked up by those anyway.
X86_FUNC(sub_0002F120) {
    static double part = 0;
    if (g_fast) {
        uint32_t step = ctx.esp + 4;
        part += F32(step);
        double whole = std::floor(part + 1e-4);
        part -= whole;
        SetF32(step, float(whole));
    }
    __imp__sub_0002F120(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0006A2D0);
// a plane or a vehicle steers towards a place, thiscall (float step). It moves by the step, but it turns by a whole
// tick's angle in each frame. The turns become the frame's for the time of the call.
X86_FUNC(sub_0006A2D0) {
    uint32_t thing = ctx.ecx;
    float dt = F32(ctx.esp + 4);
    if (!g_fast || dt <= 0) {
        __imp__sub_0006A2D0(ctx, base);
        return;
    }
    float most = F32(thing + kMostTurn), more = F32(thing + kTurnMore);
    ScaleF32(thing + kTurn, dt);
    ScaleF32(thing + kPitch, dt);
    ScaleF32(thing + kMostTurn, dt);
    ScaleF32(thing + kTurnMore, double(dt) * dt);
    __imp__sub_0006A2D0(ctx, base);
    ScaleF32(thing + kTurn, 1.0 / dt);
    ScaleF32(thing + kPitch, 1.0 / dt);
    SetF32(thing + kMostTurn, most);
    SetF32(thing + kTurnMore, more);
}

// at 0x6A55F and 0x6A720, the same is on its course: st0 what is left of its turn
void TurnLeft(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) = PerStep(X87_ST(0));
}

// 16859, 1699D, on the way to a place (0x16820): it has arrived when nearer than twice what the last frame came nearer
void ArriveNear(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) /= g_step;
}

X86_EXTERN_FUNC(__imp__sub_000A8130);
// the frame number as seconds, on st0: menus
X86_FUNC(sub_000A8130) {
    __imp__sub_000A8130(ctx, base);
    X87_ST(0) += g_ahead * F32(0x12E4C8);
}

// at 0x9901F and 0x9903F, a weapon has fired: st0 the ticks to its next shot, not yet added to what it counts down. It
// counts from the next frame on.
void ShotWait(X86Context& ctx, uint8_t*) {
    uint32_t update = kernel::R32(ctx.ebp);  // the frame of the weapon's update (0x99400), which called this one
    X87_ST(0) += Rest(F32(update + 8));
}

// at 0x633EF, the player jumps: st0 the take-off speed
void JumpSpeed(X86Context& ctx, uint8_t*) { X87_ST(0) += kGravity / 2 * Rest(F32(ctx.ebp + 8)); }

// at 0x62F58, the player is in the air: st0 and st1 the speed the stick asks for, a tenth of which is added
void AirSpeed(X86Context& ctx, uint8_t*) {
    if (!g_fast) return;
    X87_ST(0) *= g_step;
    X87_ST(1) *= g_step;
}

// at 0x6303C, the player slides on a steep slope, and the speed is about to be multiplied by what is left
void SlideSpeed(X86Context& ctx, uint8_t*) {
    double left = F32(ctx.ebx + kSlideSpeed);
    if (!g_fast || left <= 0) return;
    ScaleF32(ctx.ebx + kSideways, PerStep(left) / left);
    ScaleF32(ctx.ebx + kForward, PerStep(left) / left);
}

// at 0x62E7C, the player is on a ladder, and the speed forward is about to be halved
void LadderSpeed(X86Context& ctx, uint8_t*) {
    if (g_fast) ScaleF32(ctx.ebx + kForward, PerStep(kLadderSpeed) / kLadderSpeed);
}

// at 0x5D054 and 0x5D15C: st0 the most the view turns by chance, each second. Turns that add up by chance grow with the
// square root of their number.
void ShakeSize(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) /= std::sqrt(double(g_step));
}

// at 0x5D0A7: st0 how much the shaking of a hurt player grows or fades in a frame
void ShakeGrowth(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) *= g_step;
}

// at 0x63678: st0 the step, about to be used as the part of the kick that the view takes in this frame. The frames of
// one tick take it all; a part of what is left each time would trail off, and the game drops the last of it.
void KickPart(X86Context& ctx, uint8_t*) {
    static float left = 0;      // of the kick, after the last frame
    static double ticks = 1.0;  // and the time for it
    double step = X87_ST(0);
    if (!g_fast || step <= 0) return;
    float kick = F32(ctx.ebx + kViewKick);
    if (kick > left + 1e-5f) ticks = 1.0;  // another one
    double part = step < ticks - 1e-3 ? step / ticks : 1.0;
    ticks -= step;
    left = float(kick * (1.0 - part));
    X87_ST(0) = part;
}

// at 0x58BB2 and 0x66AB3, one look on a soldier's face goes over to another: st0 what is added to its share
void FaceSpeed(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) *= g_step;
}

// at 0x664BF, a soldier turns the head to the player, or back: st0 the frames since it began, about to be divided by
// all it takes. LookCount counts whole ticks; the part of one that had gone by at the last frame comes on top.
void LookPart(X86Context& ctx, uint8_t*) {
    if (!g_fast) return;
    double part = g_part + g_whole - g_step;
    X87_ST(0) = std::min(X87_ST(0) + part, double(int32_t(kernel::R32(ctx.ebx + kLookTicks))));
}

// at 0x66998, the same: eax the frames since it began, about to get one more
void LookCount(X86Context& ctx, uint8_t*) {
    if (g_fast) ctx.eax = std::min(ctx.eax + g_whole, kernel::R32(ctx.ebx + kLookTicks)) - 1;
}

// at 0x8714D, the compass: st0 its speed, slowed down once for this frame, and ecx how often that was
void CompassSlows(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) *= std::pow(kCompassLeft, double(F32(ctx.ebp + 0xC)) - ctx.ecx);
}

// at 0x87266: st0 how far it is from where it should point, about to be added to its speed
void CompassPull(X86Context& ctx, uint8_t*) {
    if (g_fast) X87_ST(0) *= F32(ctx.ebp + 0xC);
}

// 1CDBB, 1D05B, 1D2A3, what a soldier or the player moved in the last frame, just written. A soldier's aim strays by how
// fast the target passes (0x12A80)
void MovedSpeed(X86Context& ctx, uint8_t*) {
    if (!g_fast) return;
    for (uint32_t i = 0; i < 3; ++i) ScaleF32(ctx.esi + kMoved + 4 * i, 1.0 / g_step);
}
