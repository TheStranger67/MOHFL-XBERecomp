// Aim down sights. Aiming only zooms the view in the game: but for the scoped rifles, whose scope takes the screen, the
// weapon stays at the hip. With the option on it comes up to the middle of the screen, its sights on the point the shots
// go to, and the crosshair is hidden. It goes back to the hip for a reload, a strike or a change of weapons.
//
// The weapon in hand is an item of the player's (+0x56C, the index at +0x568). Item 0x65190 places it each frame, from
// its position (+0x3470: right, forward, up from the eye) and its turn (+0x3480, radians), which come from the weapon's
// own data and never change: both get the weapon's pose added for that call.
#include <algorithm>
#include <cstring>
#include <iterator>

#include "common/options.h"
#include "game/ads.h"
#include "game/player.h"
#include "xdk/hle.h"

namespace {

// player
constexpr uint32_t kSlot = 0x568, kItems = 0x56C, kSlots = 64;
constexpr uint32_t kAimFlags = 0x4E4;  // byte
constexpr uint8_t kAiming = 0x10;
constexpr uint32_t kFlags = 0x4E6;  // byte
constexpr uint8_t kOnGun = 0x01;
constexpr uint32_t kPort = 0x750;  // the controller port the player is on
constexpr uint32_t kMachine = 0x3E0;
// the character's state machine (see fire.cpp)
constexpr uint32_t kLayers = 0x4, kLayerState = 0x1C;
constexpr uint32_t kReady = 6, kFiring = 8;  // 7 strikes, 0xA reloads, 0xC and 0xD change weapons
// item
constexpr uint32_t kItemPlayer = 0x34F0, kItemWeapon = 0x34F4;
constexpr uint32_t kPosition = 0x3470, kTurn = 0x3480;  // three floats each
constexpr uint32_t kCrosshair = 0x34FC;                 // its image, 0 for none
constexpr uint32_t kAimType = 0x3530;                   // 0 does not aim, 2 zooms, 3 has a scope
constexpr uint32_t kZooms = 2, kScope = 3;
// weapon
constexpr uint32_t kWeaponType = 0x2E4;

constexpr float kRaiseTime = 10.0f;  // sixtieths of a second from the hip to the sights

// what brings a weapon's sights to the middle of the view: right, forward, up, then the turn about each
struct Pose {
    uint32_t type;  // the weapon's
    float add[6];
};
constexpr Pose kPoses[] = {
    {0x06, {-0.1384f, 0.0025f, 0.1566f, 0.1492f, 0.069f, 0.1361f}},     // Colt .45
    {0x07, {-0.1582f, 0, 0.1707f, 0.154f, 0.0688f, 0.1513f}},           // Walther P38
    {0x08, {-0.1182f, 0, 0.148f, 0.099f, 0.0688f, 0.0624f}},            // silenced pistol
    {0x0E, {-0.1059f, 0, 0.0648f, 0.0134f, 0.002f, 0.0551f}},           // M1 Garand
    {0x14, {-0.11f, 0.0012f, 0.0683f, -0.0233f, 0.0534f, 0.0447f}},     // Thompson
    {0x15, {-0.1373f, 0, 0.0935f, 0.0663f, 0.0001f, 0.0643f}},          // MP-40
    {0x18, {-0.1046f, -0.0012f, 0.0685f, 0.0396f, 0.054f, 0.0563f}},    // StG 44
    {0x19, {-0.1094f, 0, 0.0841f, 0.0502f, 0.0538f, 0.067f}},           // BAR
    {0x1D, {-0.1168f, 0.1001f, 0.0576f, -0.0235f, -0.0001f, 0.0366f}},  // shotgun
};

// each player's weapon in hand, by controller port
struct Hand {
    uint32_t player = 0;
    uint32_t item = 0;
    const Pose* pose = nullptr;
    float raised = 0;  // 0 at the hip to 1 at the sights
};
Hand g_hands[4];

uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }
float F32(uint32_t addr) {
    float f;
    std::memcpy(&f, kernel::HostPtr(addr), sizeof(f));
    return f;
}
void SetF32(uint32_t addr, float f) { std::memcpy(kernel::HostPtr(addr), &f, sizeof(f)); }

uint32_t ItemInHand(uint32_t player) {
    uint32_t slot = kernel::R32(player + kSlot);
    return slot < kSlots ? kernel::R32(player + kItems + 4 * slot) : 0;
}

const Pose* FindPose(uint32_t item) {
    uint32_t weapon = kernel::R32(item + kItemWeapon);
    if (!weapon) return nullptr;
    uint32_t type = kernel::R32(weapon + kWeaponType);
    for (const Pose& p : kPoses)
        if (p.type == type) return &p;
    return nullptr;
}

// the state of the first layer of the character's state machine
uint32_t State(uint32_t player) {
    uint32_t machine = kernel::R32(player + kMachine), layers = machine ? kernel::R32(machine + kLayers) : 0;
    return layers ? *static_cast<const uint16_t*>(kernel::HostPtr(layers + kLayerState)) : 0;
}

// aims, and neither reloads, strikes nor changes weapons
bool AtSights(uint32_t player, uint32_t item) {
    if (!(Byte(player + kAimFlags) & kAiming) || (Byte(player + kFlags) & kOnGun) ||
        kernel::R32(item + kAimType) != kZooms)
        return false;
    uint32_t state = State(player);
    return state == kReady || state == kFiring;
}

Hand* HandOf(uint32_t player) {
    for (Hand& h : g_hands)
        if (h.player == player) return &h;
    return nullptr;
}

float Smooth(float t) { return t * t * (3 - 2 * t); }

}  // namespace

void game::UpdateAds(uint32_t player, float dt) {
    uint32_t port = kernel::R32(player + kPort);
    if (port >= std::size(g_hands)) return;
    Hand& hand = g_hands[port];
    uint32_t item = ItemInHand(player);
    if (player != hand.player || item != hand.item) hand = {player, item};
    // looked up each time: another level's weapon may be at the same address
    hand.pose = item ? FindPose(item) : nullptr;
    if (!hand.pose) {
        hand.raised = 0;
        return;
    }
    float step = std::max(dt, 0.0f) / kRaiseTime;
    bool raise = Opt().aim_down_sights && AtSights(player, item);
    hand.raised = std::clamp(hand.raised + (raise ? step : -step), 0.0f, 1.0f);
}

bool game::SightsUp(uint32_t player) {
    const Hand* hand = HandOf(player);
    return hand && hand->pose && hand->raised > 0;
}

bool game::InScope(uint32_t player) {
    if (!(Byte(player + kAimFlags) & kAiming)) return false;
    uint32_t item = ItemInHand(player);
    return item && kernel::R32(item + kAimType) == kScope;
}

X86_EXTERN_FUNC(__imp__sub_00065190);
// places the weapon in hand (this = item), thiscall
X86_FUNC(sub_00065190) {
    uint32_t item = ctx.ecx;
    const Hand* hand = HandOf(kernel::R32(item + kItemPlayer));
    if (!hand || hand->item != item || !hand->pose || hand->raised <= 0) {
        __imp__sub_00065190(ctx, base);
        return;
    }
    float old[6], part = Smooth(hand->raised);
    auto field = [&](uint32_t i) { return item + (i < 3 ? kPosition + 4 * i : kTurn + 4 * (i - 3)); };
    for (uint32_t i = 0; i < 6; i++) {
        old[i] = F32(field(i));
        SetF32(field(i), old[i] + part * hand->pose->add[i]);
    }
    __imp__sub_00065190(ctx, base);
    for (uint32_t i = 0; i < 6; i++) SetF32(field(i), old[i]);
}

X86_EXTERN_FUNC(__imp__sub_0005E950);
// draws the crosshair or the scope (this = player, the view), thiscall, ret 4
X86_FUNC(sub_0005E950) {
    uint32_t item = game::SightsUp(ctx.ecx) ? HandOf(ctx.ecx)->item : 0;
    uint32_t image = item ? kernel::R32(item + kCrosshair) : 0;
    if (image) kernel::W32(item + kCrosshair, 0);
    __imp__sub_0005E950(ctx, base);
    if (image) kernel::W32(item + kCrosshair, image);
}
