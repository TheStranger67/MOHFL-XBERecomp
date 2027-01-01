// Quick tap fire. Fire takes the character into its firing state, where the weapon fires at its own rate (the frames
// between shots of its definition, +6) for as long as fire is held. Let go, the character stays in that state for a
// while after the last shot, and a press in that time does nothing: with the automatic weapons that is about half a
// second, so an MP-40 tapped fired about twice a second where held it fires ten times. With the option on, such a press
// starts the next shot once the weapon is ready for it, the way holding fire does: a tap never fires sooner than holding
// fire would have, and one let go before the weapon is ready does nothing.
//
// Player::Update (0x61B70) sends the character's state machine (player +0x3E0) event 0x10 with the fire value each
// frame fire is held, and event 0x94 when it is let go, through 0x2E850 (cdecl: machine, event, value, 0, 1). The
// machine's layers (machine +4, 0x20 each; their count a word at +0x58 of the machine's definition, machine +0) each
// have a state, a word at +0x1C. The firing state's script calls Player::StartFire (0x5D5C0, thiscall: player, value),
// which adds the weapon's kick to the view and pulls its trigger (weapon +0x2D8: 0 pulled, 1 let go). The weapon's
// update (0x99400) then fires if its countdown (+0x2D4), which goes on while the trigger is let go, has run out, there
// is a round in the clip and it is not marked empty.
//
// The update in which the countdown runs out sends the machine event 0x15, and if fire is held then the firing state
// begins again: that is how holding fire repeats, and a press that is early but held needs no help. A later press gets
// that event again from here. Calling StartFire instead would fire too, but the machine would not know: its state would
// end on its own time and begin again with the weapon not ready, which kicks the view with no shot.
//
// M1 Garand early reload. The reload key sends event 0x11, and the state's script reloads any weapon with rounds missing
// on it but the M1 Garand, which has to be empty. With the option on the clip reads as empty while the script decides:
// the event's last argument has it decide at once and not when the machine is next updated. The rounds left in the clip
// go back to the reserve, as with the other weapons.
#include <cstring>

#include "common/options.h"
#include "game/player.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kSendEvent = 0x2E850;
constexpr uint32_t kFireEvent = 0x10, kReloadEvent = 0x11, kReadyEvent = 0x15, kLetGoEvent = 0x94;
// player
constexpr uint32_t kMachine = 0x3E0;
constexpr uint32_t kFlags = 0x4E6;  // byte, 1 on a mounted gun
constexpr uint8_t kOnGun = 0x01;
constexpr uint32_t kGunWeapon = 0x6EC;
constexpr uint32_t kSlot = 0x568, kItems = 0x56C, kSlots = 64;  // the weapon in hand: an index in the items
constexpr uint32_t kItemWeapon = 0x34F4;
// weapon
constexpr uint32_t kDefinition = 0x2A0, kClipSize = 0x4;  // int16
constexpr uint32_t kType = 0x2E4, kGarand = 0x0E;
constexpr uint32_t kReserve = 0x2D0;    // int16
constexpr uint32_t kTrigger = 0x2D8;
constexpr uint32_t kPulled = 0, kLetGo = 1;
constexpr uint32_t kClip = 0x2D2;       // int16
constexpr uint32_t kCountdown = 0x2D4;  // float, frames to the next shot
constexpr uint32_t kWeaponFlags = 0x2EC;
constexpr uint8_t kEmpty = 0x01;
// state machine
constexpr uint32_t kLayers = 0x4, kLayerSize = 0x20, kLayerState = 0x1C, kLayerCount = 0x58;
constexpr uint32_t kMaxLayers = 4;

constexpr uint64_t kNoState = ~0ull;

uint16_t Word(uint32_t addr) { return *static_cast<const uint16_t*>(kernel::HostPtr(addr)); }
uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }

// the states of the machine's first layers, one word each
uint64_t States(uint32_t machine) {
    uint32_t def = kernel::R32(machine), layers = kernel::R32(machine + kLayers);
    if (!def || !layers) return kNoState;
    uint32_t count = Word(def + kLayerCount);
    if (!count) return kNoState;
    uint64_t states = 0;
    for (uint32_t i = 0; i < count && i < kMaxLayers; i++)
        states |= uint64_t(Word(layers + i * kLayerSize + kLayerState)) << (16 * i);
    return states;
}

uint32_t Weapon(uint32_t player) {
    if (Byte(player + kFlags) & kOnGun) return kernel::R32(player + kGunWeapon);
    uint32_t slot = kernel::R32(player + kSlot);
    if (slot >= kSlots) return 0;
    uint32_t item = kernel::R32(player + kItems + 4 * slot);
    return item ? kernel::R32(item + kItemWeapon) : 0;
}

// what the weapon's update asks before it fires
bool Ready(uint32_t weapon) {
    float countdown = *static_cast<const float*>(kernel::HostPtr(weapon + kCountdown));
    return countdown <= 0 && int16_t(Word(weapon + kClip)) > 0 && !(Byte(weapon + kWeaponFlags) & kEmpty);
}

// an M1 Garand with some of its clip used, and rounds to fill it
bool GarandPartlyUsed(uint32_t weapon) {
    if (!weapon || kernel::R32(weapon + kType) != kGarand) return false;
    int clip = int16_t(Word(weapon + kClip)), size = int16_t(Word(kernel::R32(weapon + kDefinition) + kClipSize));
    return clip > 0 && clip < size && int16_t(Word(weapon + kReserve)) > 0;
}

// each player's, by controller port
struct Shots {
    // the states the machine fired in, with the weapon seen firing there, until it is seen in others
    uint64_t firing = kNoState;
    uint32_t weapon = 0;
    uint32_t ready_updates = 0;  // how many of that weapon's last updates left it ready to fire
    bool new_press = true;  // fire was let go, and no press since has pulled the trigger or moved the machine
};
Shots g_shots[game::kPlayerPorts];

// the port of the player with this state machine, -1 for anybody else's
int PortOf(uint32_t machine) {
    for (int port = 0; machine && port < game::kPlayerPorts; port++)
        if (uint32_t player = game::PlayerOn(port); player && kernel::R32(player + kMachine) == machine) return port;
    return -1;
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00099400);
// a weapon's update (this = weapon, time step, only the countdown), thiscall, ret 8: everyone's, not only the player's
X86_FUNC(sub_00099400) {
    uint32_t weapon = ctx.ecx;
    __imp__sub_00099400(ctx, base);
    for (Shots& s : g_shots)
        if (weapon == s.weapon) s.ready_updates = Ready(weapon) ? s.ready_updates + 1 : 0;
}

X86_EXTERN_FUNC(__imp__sub_0002E850);
// an event for a state machine (machine, event, value, 0, 1), cdecl
X86_FUNC(sub_0002E850) {
    uint32_t machine = kernel::R32(ctx.esp + 4);
    uint32_t event = Word(ctx.esp + 8);
    bool ours = event == kFireEvent || event == kLetGoEvent || event == kReloadEvent;
    int port = ours ? PortOf(machine) : -1;
    if (port < 0) {
        __imp__sub_0002E850(ctx, base);
        return;
    }
    Shots& shots = g_shots[port];
    uint32_t weapon = Weapon(game::PlayerOn(port));
    if (event == kReloadEvent) {
        bool early = game::Opt().garand_reload && GarandPartlyUsed(weapon);
        uint16_t rounds = early ? Word(weapon + kClip) : 0;
        if (early) {
            std::memset(kernel::HostPtr(weapon + kClip), 0, sizeof(rounds));
            kernel::W32(ctx.esp + 20, 1);
        }
        __imp__sub_0002E850(ctx, base);
        if (early) std::memcpy(kernel::HostPtr(weapon + kClip), &rounds, sizeof(rounds));
        return;
    }
    uint64_t before = States(machine);
    bool pulled = weapon && kernel::R32(weapon + kTrigger) == kPulled;
    if (pulled) {
        if (weapon != shots.weapon) shots.ready_updates = 0;
        shots.weapon = weapon;
        shots.firing = before;
    } else if (before != shots.firing || weapon != shots.weapon) {
        shots.firing = kNoState;
    }
    if (event == kLetGoEvent) {
        shots.new_press = true;
        __imp__sub_0002E850(ctx, base);
        return;
    }
    __imp__sub_0002E850(ctx, base);
    if (pulled || States(machine) != before) shots.new_press = false;
    // a new press the machine takes no notice of, in the state it fired in, the same weapon's trigger let go; ready since
    // an update ago, as the one it became ready in may have started the shot already
    if (!game::Opt().quick_tap_fire || !shots.new_press || shots.firing == kNoState ||
        kernel::R32(weapon + kTrigger) != kLetGo || !Ready(weapon) || shots.ready_updates < 2)
        return;
    shots.new_press = false;
    kernel::CallGuest(ctx, kSendEvent, {machine, kReadyEvent, 0, 0, 1});
}
