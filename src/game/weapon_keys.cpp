// The keys for each weapon, the one that throws a grenade, and the wheel as a scope's zoom.
//
// The game only knows the next and the previous weapon. Both are events for the player's state machine (player +0x3E0,
// 0x12 and 0x13, sent as in fire.cpp), whose script lowers the weapon, calls 0x5C850 and brings the new one up. 0x5C850
// (this = player, direction, slot) takes the next slot with a weapon that can be used, or with a slot given only that
// one. So a weapon's key sends the event for the next weapon, and the call that follows gets the slot.
//
// The items are at player +0x56C, one a slot, and +0x568 is the slot in hand. A level fills the slots of all its
// weapons, those the player does not have too. The weapons are numbered in the order of their slots, which is the one
// the next weapon goes in, with the grenades last.
//
// With a grenade in hand fire draws the arm back for as long as it is held, the machine's state 0x10, and throws when
// let go, 0x12, the farther the longer it was held. The grenade's key takes one in hand and is fire for it from there
// on, and the weapon before is taken again. The states for lowering a weapon (0xC) and raising one (0xD) wait for the
// event that their animation is over (0x1A): sent at once, the arm is on its way back in the update of the key.
//
// A scope's zoom is the view it is on its way to (player +0x53C, degrees), which the direction pad moves.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

#include "common/keyboard_mouse.h"
#include "game/ads.h"
#include "game/player.h"
#include "game/weapon_keys.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kSendEvent = 0x2E850;
constexpr uint32_t kNextWeapon = 0x12, kAnimationEnd = 0x1A;
constexpr uint32_t kLayers = 0x4, kLayerState = 0x1C;  // the state machine's (see fire.cpp)
constexpr int kLowering = 0xC, kRaising = 0xD, kArmBack = 0x10, kThrowing = 0x12;  // its states
// player
constexpr uint32_t kMachine = 0x3E0;
constexpr uint32_t kFlags = 0x4E6;  // byte
constexpr uint8_t kOnGun = 0x01;
constexpr uint32_t kMoreFlags = 0x4E7;  // byte
constexpr uint8_t kNoWeapons = 0x01, kDead = 0x02;
constexpr uint32_t kScopeView = 0x53C;
constexpr uint32_t kSlot = 0x568, kItems = 0x56C, kSlots = 45;
// item
constexpr uint32_t kItemWeapon = 0x34F4, kItemFlags = 0x3556;  // byte
constexpr uint8_t kHas = 0x04;
// weapon
constexpr uint32_t kReserve = 0x2D0, kClip = 0x2D2;  // int16
constexpr uint32_t kCountdown = 0x2D4;  // float, frames to the next shot or throw, which go by only in hand
constexpr uint32_t kWeaponType = 0x2E4;
constexpr uint32_t kFragGrenade = 0x21, kStickGrenade = 0x22;
// a scope's limits, and what a notch of the wheel leaves of its view
constexpr float kLeastView = 5, kMostView = 35, kNotch = 0.8f;

constexpr int kNoSlot = -1;
constexpr uint64_t kPatienceMs = 1500;  // a reload or a shot may hold a change back for a while

int g_wanted = kNoSlot;  // the slot a key asked for, until it is in hand
uint64_t g_wanted_ms = 0;

// a grenade the key is throwing
bool g_throw = false;
uint64_t g_throw_ms = 0;
bool g_arm_back = false;     // it has come as far as the arm drawn back
int g_grenade = kNoSlot;     // the last one in hand
int g_after_throw = kNoSlot;  // the weapon to go back to
float g_thrown_frames = 0;   // since it left the hand
constexpr float kHandGone = 36;  // by then the hand is out of the picture
constexpr float kSwing = 12;     // the grenade leaves the hand no sooner than this after the key

uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }
int Short(uint32_t addr) { return *static_cast<const int16_t*>(kernel::HostPtr(addr)); }

uint64_t NowMs() {
    auto since = std::chrono::steady_clock::now().time_since_epoch();
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

uint32_t WeaponAt(uint32_t player, int slot) {
    if (slot < 0 || slot >= int(kSlots)) return 0;
    uint32_t item = kernel::R32(player + kItems + 4 * uint32_t(slot));
    return item ? kernel::R32(item + kItemWeapon) : 0;
}

bool Grenade(uint32_t weapon) {
    uint32_t type = kernel::R32(weapon + kWeaponType);
    return type == kFragGrenade || type == kStickGrenade;
}

// as the game asks (0x64EE0): the player has it, or some of these grenades
bool Usable(uint32_t player, int slot) {
    uint32_t weapon = WeaponAt(player, slot);
    if (!weapon) return false;
    if (Grenade(weapon)) return Short(weapon + kClip) + Short(weapon + kReserve) != 0;
    return Byte(kernel::R32(player + kItems + 4 * uint32_t(slot)) + kItemFlags) & kHas;
}

int State(uint32_t player) {
    uint32_t layers = kernel::R32(kernel::R32(player + kMachine) + kLayers);
    return layers ? Short(layers + kLayerState) : -1;
}

void Send(X86Context& ctx, uint32_t player, uint32_t event) {
    constexpr uint32_t kAtOnce = 1;
    kernel::CallGuest(ctx, kSendEvent, {kernel::R32(player + kMachine), event, 0, 0, kAtOnce});
}

std::vector<int> Slots(uint32_t player, bool grenades) {
    std::vector<int> out;
    for (int slot = 0; slot < int(kSlots); slot++)
        if (Usable(player, slot) && Grenade(WeaponAt(player, slot)) == grenades) out.push_back(slot);
    return out;
}

int SlotFor(uint32_t player, int key) {
    std::vector<int> all = Slots(player, false), grenades = Slots(player, true);
    all.insert(all.end(), grenades.begin(), grenades.end());
    return key >= 1 && key <= int(all.size()) ? all[size_t(key) - 1] : kNoSlot;
}

void ZoomScope(uint32_t player) {
    bool scoped = game::InScope(player);
    game::SetScoped(scoped);
    int notches = game::TakeZoom();
    if (!scoped || !notches) return;
    float view;
    std::memcpy(&view, kernel::HostPtr(player + kScopeView), sizeof(view));
    for (; notches > 0; notches--) view *= kNotch;
    for (; notches < 0; notches++) view /= kNotch;
    view = std::clamp(view, kLeastView, kMostView);
    std::memcpy(kernel::HostPtr(player + kScopeView), &view, sizeof(view));
}

bool InHand(uint32_t player, int slot) { return int(kernel::R32(player + kSlot)) == slot; }

void Want(int slot) {
    g_wanted = slot;
    g_wanted_ms = NowMs();
}

void StartThrow(uint32_t player) {
    std::vector<int> grenades = Slots(player, true);
    if (grenades.empty()) return;
    int in_hand = int(kernel::R32(player + kSlot));
    uint32_t weapon = WeaponAt(player, in_hand);
    if (weapon && !Grenade(weapon)) g_after_throw = in_hand;
    else if (!g_throw) g_after_throw = g_wanted;
    if (!Usable(player, g_grenade)) g_grenade = grenades[0];
    g_throw = true;
    g_throw_ms = NowMs();
    g_arm_back = false;
    Want(InHand(player, g_grenade) ? kNoSlot : g_grenade);
}

// the grenade's time between throws goes by in the pocket too, as it is put there before that is over
float Countdown(uint32_t player, float dt) {
    uint32_t grenade = WeaponAt(player, g_grenade);
    if (!grenade) return 0;
    float frames;
    std::memcpy(&frames, kernel::HostPtr(grenade + kCountdown), sizeof(frames));
    if (InHand(player, g_grenade) || frames <= 0) return frames;
    frames = std::max(frames - dt, 0.0f);
    std::memcpy(kernel::HostPtr(grenade + kCountdown), &frames, sizeof(frames));
    return frames;
}

// fire is held with the grenade in hand until its key is let go, and the weapon before is taken again
void UpdateThrow(uint32_t player, bool can, float dt) {
    int state = State(player);
    float countdown = Countdown(player, dt);
    if (g_throw && InHand(player, g_grenade) && state == kArmBack) {
        g_arm_back = true;
    } else if (g_throw && g_arm_back) {
        g_throw = false;
        if (InHand(player, g_grenade)) Want(g_after_throw);
    }
    // the key let go before the grenade was there still throws it, unless something held it back for long
    if (!can || (!g_arm_back && !game::GrenadeHeld() && NowMs() - g_throw_ms > kPatienceMs)) g_throw = false;
    if (state == kThrowing && g_wanted != kNoSlot) g_wanted_ms = NowMs();
    bool ready = g_throw && InHand(player, g_grenade);
    game::TakeFire(ready, ready && (!g_arm_back || game::GrenadeHeld() || countdown > kSwing));
}

// the weapon wanted is taken in hand
void UpdateWanted(X86Context& ctx, uint32_t player, bool can) {
    if (g_wanted == kNoSlot) return;
    bool lowering = State(player) == kLowering;  // a change is under way: it gets the slot
    bool late = NowMs() - g_wanted_ms > kPatienceMs && !(g_throw && game::GrenadeHeld());
    if (!can || !Usable(player, g_wanted) || late || (InHand(player, g_wanted) && !lowering)) {
        g_wanted = kNoSlot;
        return;
    }
    if (!lowering) Send(ctx, player, kNextWeapon);
}

// To a grenade to throw there is no waiting: the weapon before is not seen lowered nor the grenade raised. No more is
// the next grenade raised after the throw and lowered on the way back.
void SkipAnimations(X86Context& ctx, uint32_t player, float dt) {
    auto grenade_in_hand = [&] {
        uint32_t weapon = WeaponAt(player, int(kernel::R32(player + kSlot)));
        return weapon && Grenade(weapon);
    };
    // lowering a scope has two animations
    for (int i = 0; i < 2 && State(player) == kLowering && (g_throw || grenade_in_hand()); i++)
        Send(ctx, player, kAnimationEnd);
    if (g_throw && State(player) == kRaising && InHand(player, g_grenade)) Send(ctx, player, kAnimationEnd);
    bool thrown = State(player) == kThrowing && grenade_in_hand() &&
                  !Short(WeaponAt(player, int(kernel::R32(player + kSlot))) + kClip);
    g_thrown_frames = thrown ? g_thrown_frames + dt : 0;
    if (g_wanted != kNoSlot && g_thrown_frames > kHandGone) Send(ctx, player, kAnimationEnd);
}

}  // namespace

void game::UpdateWeaponKeys(X86Context& ctx, uint32_t player, float dt) {
    ZoomScope(player);
    int in_hand = int(kernel::R32(player + kSlot));
    uint32_t weapon = WeaponAt(player, in_hand);
    if (weapon && Grenade(weapon) && !g_throw) g_grenade = in_hand;
    if (int key = TakeWeaponKey(); key == kGrenadeKey) {
        StartThrow(player);
    } else if (key) {
        if (g_throw) g_after_throw = SlotFor(player, key);
        else Want(SlotFor(player, key));
    }
    // as Player::Update does before it sends the event for the next weapon
    bool can = !(Byte(player + kMoreFlags) & (kNoWeapons | kDead)) && !(Byte(player + kFlags) & kOnGun);
    UpdateWanted(ctx, player, can);
    SkipAnimations(ctx, player, dt);
    UpdateThrow(player, can, dt);
}

std::string game::DescribeWeapons(uint32_t player) {
    char text[64];
    std::snprintf(text, sizeof(text), "weapons: in hand %d, view %.1f, wanted %d,", int(kernel::R32(player + kSlot)),
                  *static_cast<const float*>(kernel::HostPtr(player + kScopeView)), g_wanted);
    std::string out = text;
    for (int slot = 0; slot < int(kSlots); slot++) {
        uint32_t weapon = WeaponAt(player, slot);
        if (!weapon) continue;
        std::snprintf(text, sizeof(text), " %d%s type %X %d+%d", slot, Usable(player, slot) ? "" : "(not had)",
                      kernel::R32(weapon + kWeaponType), Short(weapon + kClip), Short(weapon + kReserve));
        out += text;
    }
    return out;
}

X86_EXTERN_FUNC(__imp__sub_0005C850);
// takes another weapon in hand (this = player, direction, slot or -1), thiscall, ret 8
X86_FUNC(sub_0005C850) {
    if (g_wanted != kNoSlot && ctx.ecx == game::LocalPlayer() && int(kernel::R32(ctx.esp + 8)) == kNoSlot &&
        Usable(ctx.ecx, g_wanted)) {
        kernel::W32(ctx.esp + 8, uint32_t(g_wanted));
        g_wanted = kNoSlot;
    }
    __imp__sub_0005C850(ctx, base);
}
