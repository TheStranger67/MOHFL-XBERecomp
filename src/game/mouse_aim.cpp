// Mouse aim. A controller keeps the game's own aim; the mouse turns the view directly, by exactly its motion, with none
// of the stick's dead zone, curve or top speed.
//
// Player::Update (0x61B70, this = player, the frame's time step its one argument) reads the sticks and turns them into a
// yaw and a pitch rate. Both of its ways to use them, on foot (free, aiming or through a scope) and on a mounted gun,
// first pass the rates through 0x5CFA0, which adds the sway of a hit or of a run to them, and then add rate x time step
// to the angles: the player's own (+0x3E8 yaw, +0x3EC pitch) or the gun's (+0x528, +0x52C), inside their limits. So the
// mouse's motion over the time step goes onto the rates as 0x5CFA0 leaves them.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>

#include "common/aspect.h"
#include "common/controllers.h"
#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "common/options.h"
#include "core/log.h"
#include "game/ads.h"
#include "game/aim_walk.h"
#include "game/player.h"
#include "game/screens.h"
#include "game/weapon_keys.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kPlayerPort = 0x750;  // the controller port the player is on
// flags: 1 on a mounted gun, 0x10 on the way to one, 0x80 the player has control (off in cutscenes)
constexpr uint32_t kPlayerFlags = 0x4E6;
constexpr uint8_t kOnGun = 0x01, kMountingGun = 0x10, kHasControl = 0x80;
constexpr uint32_t kPlayerYaw = 0x3E8, kPlayerPitch = 0x3EC;
constexpr uint32_t kPlayerFov = 0x538;  // degrees; a scope's is smaller

std::atomic<uint32_t> g_players[game::kPlayerPorts] = {};  // PlayerOn
std::atomic<uint32_t> g_scoped{0};  // a bit for the port of each player who looks through a scope

constexpr float kRadiansPerCount = 0.0004f;  // at 100%: about 37 degrees an inch at 1600 dpi
constexpr uint64_t kStaleMs = 250;           // motion from before a pause or a loading screen turns nothing

float F32(uint32_t addr) {
    float f;
    std::memcpy(&f, kernel::HostPtr(addr), sizeof(f));
    return f;
}

void AddF32(uint32_t addr, float v) {
    float f = F32(addr) + v;
    std::memcpy(kernel::HostPtr(addr), &f, sizeof(f));
}

uint64_t NowMs() {
    auto since = std::chrono::steady_clock::now().time_since_epoch();
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

// a count turns the view by the same distance on the screen at any zoom
float ZoomScale(float fov) {
    if (!(fov > 0.5f && fov < game::kNormalView)) return 1.0f;
    constexpr float kRadians = 3.14159265f / 180.0f;
    return std::tan(fov * kRadians) / std::tan(game::kNormalView * kRadians);
}

// the player's angles and speed in the log twice a second, for tests (dev_script.cpp)
void Trace(uint32_t player, float dt) {
    static uint64_t last = 0;
    uint64_t now = NowMs();
    if (!game::script::On() || now - last < 500) return;
    last = now;
    LOGR("player: yaw %.4f pitch %.4f fov %.1f gun %.4f %.4f speed %.4f flags %08X dt %.3f", F32(player + kPlayerYaw),
         F32(player + kPlayerPitch), F32(player + kPlayerFov), F32(player + 0x528), F32(player + 0x52C),
         std::hypot(F32(player + 0x80), F32(player + 0x84)), kernel::R32(player + 0x4E4), dt);
    LOGR("%s", game::DescribeWeapons(player).c_str());
}

}  // namespace

uint32_t game::PlayerOn(int port) { return port >= 0 && port < kPlayerPorts ? g_players[port].load() : 0; }
uint32_t game::LocalPlayer() { return PlayerOn(KeyboardPort()); }
bool game::AnyInScope() { return g_scoped != 0; }

X86_EXTERN_FUNC(__imp__sub_00061B70);
// Player::Update(this, time step), thiscall, ret 4
X86_FUNC(sub_00061B70) {
    uint32_t player = ctx.ecx;
    float dt = F32(ctx.esp + 4);
    int port = int(kernel::R32(player + kPlayerPort));
    bool local = port == game::KeyboardPort(), known = port >= 0 && port < game::kPlayerPorts;
    game::MarkInPlay();
    screens::MarginInPlay();
    if (known) g_players[port] = player;
    if (local) Trace(player, dt);
    __imp__sub_00061B70(ctx, base);
    if (known) {
        uint32_t bit = 1u << port;
        if (game::InScope(player)) g_scoped |= bit;
        else g_scoped &= ~bit;
    }
    game::UpdateAds(player, dt);
    if (local) game::UpdateWeaponKeys(ctx, player, dt);
}

X86_EXTERN_FUNC(__imp__sub_0005CFA0);
// the sway (this = player, float* pitch rate, float* yaw rate, time step), thiscall, ret 12
X86_FUNC(sub_0005CFA0) {
    uint32_t player = ctx.ecx;
    uint32_t pitch_rate = kernel::R32(ctx.esp + 4), yaw_rate = kernel::R32(ctx.esp + 8);
    float dt = F32(ctx.esp + 12);
    game::SlowWalkLook(player, pitch_rate, yaw_rate);
    __imp__sub_0005CFA0(ctx, base);
    if (int(kernel::R32(player + kPlayerPort)) != game::KeyboardPort()) return;

    static uint64_t last = 0;
    uint64_t now = NowMs();
    bool stale = now - last > kStaleMs;
    last = now;
    int32_t dx, dy;
    if (!game::TakeMouse(dx, dy) || stale || !(dt > 0)) return;
    uint8_t flags = *static_cast<const uint8_t*>(kernel::HostPtr(player + kPlayerFlags));
    if (!(flags & kOnGun) && (!(flags & kHasControl) || (flags & kMountingGun))) return;

    float scale = kRadiansPerCount * float(game::Opt().mouse_sensitivity) / 100.0f * ZoomScale(F32(player + kPlayerFov));
    if (game::Opt().invert_mouse) dy = -dy;
    // as the sticks do: right turns the yaw down, up turns the pitch down
    AddF32(yaw_rate, -float(dx) * scale / dt);
    AddF32(pitch_rate, float(dy) * scale / dt);
}
