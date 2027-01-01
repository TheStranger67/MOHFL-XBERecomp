// Walk while aiming. In the game aiming stops the player, and the stick or keys that walk sideways lean instead. With
// the option on the player walks, slower than without aiming, and does not lean.
//
// Player::Update (0x61B70, the player in ebx) does it in two places, each with a hook in config/game.toml: when aim
// starts it stops the player and notes the place to lean from (+0xE0), and then it takes one of two branches, the one
// for aiming, which looks and leans, or the one that looks and walks. The option takes the second. That one looks at
// full speed, so the slower look of the first is applied where the mouse's motion is added (mouse_aim.cpp).
//
// Aiming also moves the eyes up and down with the stick or keys that walk forward and back: back lowers a standing
// player, forward raises a crouched one (0x5DC30, 0x5DBE0). With the option on they only walk.
//
// At its end it tells the character, with event 0x82, when the player changes between standing, walking and running,
// and the weapon swings in step. At the sights (ads.cpp) that would take them off the aim, so there it is told that the
// player stands.
//
// The walk key (common/keyboard_mouse.cpp) slows the player where the pace is set too. The steps' sound, how far the
// enemies hear them and the weapon's swing follow from the speed, as with a stick held half way.
#include <cstring>

#include "common/controllers.h"
#include "common/keyboard_mouse.h"
#include "common/options.h"
#include "cpu/x86_ops.h"
#include "game/ads.h"
#include "game/aim_walk.h"
#include "xdk/hle.h"

namespace {

// player
constexpr uint32_t kAimFlags = 0x4E4;  // byte
constexpr uint8_t kAiming = 0x10;
constexpr uint32_t kStance = 0x4E5;  // byte
constexpr uint8_t kCrouched = 0x01;
constexpr uint32_t kFlags = 0x4E6;  // byte
constexpr uint8_t kOnGun = 0x01, kThroughScope = 0x02;
constexpr uint32_t kFastLook = 0x4E8;  // byte, 2 doubles the look while aiming
constexpr uint32_t kPlace = 0x240, kLeanFrom = 0xE0;     // four floats each
constexpr uint32_t kSideways = 0x90, kForward = 0x94;    // the speed asked for
constexpr uint32_t kFov = 0x538;                         // degrees
constexpr uint32_t kSlot = 0x568, kItems = 0x56C, kSlots = 64;
// item
constexpr uint32_t kAimType = 0x3530, kZooms = 2;
constexpr uint32_t kLookScale = 0x350C;
// Player::Update's own
constexpr uint32_t kOnGround = 0x1C;  // a byte on its stack

constexpr uint32_t kPort = 0x750;  // the controller port the player is on

// of the full speed: walking while aiming, and with the walk key
constexpr float kPace = 0.6f, kWalkKeyPace = 0.5f;

uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }
float F32(uint32_t addr) {
    float f;
    std::memcpy(&f, kernel::HostPtr(addr), sizeof(f));
    return f;
}
void ScaleF32(uint32_t addr, float by) {
    float f = F32(addr) * by;
    std::memcpy(kernel::HostPtr(addr), &f, sizeof(f));
}

// what a lean starts from, kept where the player is, in case the option is turned off in the middle of it
void LeanFromHere(uint32_t player) {
    std::memcpy(kernel::HostPtr(player + kLeanFrom), kernel::HostPtr(player + kPlace), 16);
}

bool WalksAiming(uint32_t player) {
    return game::Opt().walk_while_aiming && (Byte(player + kAimFlags) & kAiming) && !(Byte(player + kFlags) & kOnGun);
}

}  // namespace

void game::SlowWalkLook(uint32_t player, uint32_t pitch_rate, uint32_t yaw_rate) {
    if (!WalksAiming(player)) return;
    // as the aiming branch does (0x6258E): through a scope by its zoom, else by the weapon
    float scale = 1.0f;
    if (Byte(player + kFlags) & kThroughScope) {
        scale = (F32(player + kFov) - F32(0x12D968)) * F32(0x13671C) * F32(0x136718) + F32(0x136714);
    } else {
        uint32_t slot = kernel::R32(player + kSlot), item = slot < kSlots ? kernel::R32(player + kItems + 4 * slot) : 0;
        if (item && kernel::R32(item + kAimType) == kZooms) scale = F32(item + kLookScale);
    }
    if (Byte(player + kFastLook) & 0x02) scale *= 2;
    ScaleF32(pitch_rate, scale);
    ScaleF32(yaw_rate, scale / F32(0x12EA9C));  // only the walking branch turns this much faster
}

// at 0x6215E, aim starts: true leaves the player's speed alone
bool AimKeepsSpeed(X86Context& ctx, uint8_t*) {
    if (!WalksAiming(ctx.ebx)) return false;
    LeanFromHere(ctx.ebx);
    return true;
}

// at 0x62444, the branch for aiming or walking: true walks
bool AimWalks(X86Context& ctx, uint8_t*) {
    if (!WalksAiming(ctx.ebx)) return false;
    LeanFromHere(ctx.ebx);
    return true;
}

// at 0x630C7, the speed is set; in the air it is only added to, and crouched it is slow already
void AimWalkPace(X86Context& ctx, uint8_t*) {
    uint32_t player = ctx.ebx;
    if (!Byte(ctx.esp + kOnGround) || (Byte(player + kStance) & kCrouched)) return;
    float pace = 1.0f;
    if (int(kernel::R32(player + kPort)) == game::KeyboardPort() && game::WalkHeld()) pace = kWalkKeyPace;
    else if (WalksAiming(player)) pace = kPace;
    else return;
    ScaleF32(player + kSideways, pace);
    ScaleF32(player + kForward, pace);
}

X86_EXTERN_FUNC(__imp__sub_0005DC30);
// moves a standing player's eyes to their height, less by how far back is held, 0 to 1 (this = player), thiscall, ret 4
X86_FUNC(sub_0005DC30) {
    if (WalksAiming(ctx.ecx)) kernel::W32(ctx.esp + 4, 0);
    __imp__sub_0005DC30(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_0005DBE0);
// the same for a crouched player, more by how far forward is held
X86_FUNC(sub_0005DBE0) {
    if (WalksAiming(ctx.ecx)) kernel::W32(ctx.esp + 4, 0);
    __imp__sub_0005DBE0(ctx, base);
}

// at 0x63C90 and 0x63CD0, the player runs or walks: true takes it for standing
bool SightsStill(X86Context& ctx, uint8_t*) { return game::SightsUp(ctx.ebx); }
