// The controllers take the console's ports in the order they are plugged in, and the keyboard and mouse are on the first
// port as well: the game is played with either. In multiplayer that would leave one controller and the keyboard as one
// player. There each has a port of its own, in the order they come in: whoever presses A first is player 1. Who leaves
// again gives the place back, and the next to come in gets the first one that is free.
//
// Quitting a match starts the game anew, as a new process that goes on with the same players: the places go with it in
// the environment.
#include "common/controllers.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <iterator>
#include <mutex>

#include "common/keyboard_mouse.h"

namespace game {
namespace {

constexpr int kPorts = 4, kNone = -1;
constexpr int kKeyboard = 4, kDevices = 5;  // after the controllers
constexpr char kVariable[] = "MOHFL_PLAYERS";  // each device's port, a character each, '-' for none
constexpr uint64_t kComingInMs = 500;          // the game takes a moment to show who came in
constexpr uint16_t kStart = 0x10, kBack = 0x20;
constexpr int kButtonA = 0, kButtonB = 1;
constexpr uint8_t kPressed = 0x40;

struct Player {
    int port = kNone;
    bool ready = false;  // what was held when they lost their place, or had none yet, has been let go
    uint64_t since = 0;
};
struct Motors {
    uint16_t left = 0, right = 0;
};

std::mutex g_lock;
Player g_players[kDevices];
Stage g_stage = Stage::Single;
Motors g_motors[kPorts];    // what each controller's were last set to
bool g_connected[kPorts];   // the controllers there are
std::atomic<int> g_keyboard_port{0};
thread_local bool t_own = false;  // the controller itself is asked for, not who plays on the port

struct Own {
    Own() { t_own = true; }
    ~Own() { t_own = false; }
};

input::Pad Controller(int i) {
    Own own;
    input::Pad pad = input::Poll(i);
    g_connected[i] = pad.connected;
    return pad;
}

bool There(int device) { return device == kKeyboard || g_connected[device]; }

int DeviceOn(int port) {
    for (int i = 0; i < kDevices; i++)
        if (g_players[i].port == port) return i;
    return kNone;
}

int FreePort() {
    int port = 0;
    while (port < kPorts && DeviceOn(port) != kNone) port++;
    return port;
}

void Changed() {
    char ports[kDevices + 1] = {};
    for (int i = 0; i < kDevices; i++) ports[i] = g_players[i].port == kNone ? '-' : char('0' + g_players[i].port);
    SetEnvironmentVariableA(kVariable, ports);
    g_keyboard_port = g_stage == Stage::Single ? 0 : g_players[kKeyboard].port;
}

// the players of the match before the game started anew; for want of them the keyboard's and then the controllers'
void Restore() {
    char ports[kDevices + 1] = {};
    bool kept = GetEnvironmentVariableA(kVariable, ports, sizeof(ports)) == kDevices;
    bool any = false;
    for (int i = 0; i < kDevices; i++) {
        int port = kept && ports[i] >= '0' && ports[i] < '0' + kPorts ? ports[i] - '0' : kNone;
        g_players[i] = {port};
        any |= port != kNone;
    }
    if (any || g_stage == Stage::Joining) return;
    g_players[kKeyboard].port = 0;
    for (int i = 0; i + 1 < kPorts; i++) g_players[i].port = i + 1;
}

// the game goes from one player to several or back, and those who left lose their places
void Follow() {
    Stage was = g_stage;
    g_stage = GameStage();
    if ((was == Stage::Single) != (g_stage == Stage::Single)) {
        // what is held would be pressed anew on another port
        SettlePads();
        SettleKeys();
        Own own;
        for (int i = 0; i < kPorts; i++) {
            g_motors[i] = {};
            input::Rumble(i, 0, 0);
        }
        if (was == Stage::Single) Restore();
        Changed();
    }
    if (g_stage != Stage::Joining) return;
    for (Player& p : g_players) {
        if (p.port == kNone || !AsksToJoin(p.port) || GetTickCount64() - p.since < kComingInMs) continue;
        p = {};
        Changed();
    }
}

// Somebody without a place, on the first free port: on the players' screen A gives them that one, and is seen there.
// True when it did.
bool ComesIn(int device, int port, input::Pad& pad, bool listens) {
    Player& p = g_players[device];
    bool a = pad.analog[kButtonA] > kPressed, start = pad.buttons & kStart;
    if (!listens || !p.ready) {
        p.ready = listens && !a && !start && pad.analog[kButtonB] <= kPressed;
        pad = {.connected = pad.connected};
        return false;
    }
    if (g_stage != Stage::Joining) return false;
    if ((a || (start && !(pad.buttons & kBack))) && AsksToJoin(port)) {  // with Back it opens the settings panel
        p.port = port;
        p.since = GetTickCount64();
        Changed();
        return true;
    }
    pad.analog[kButtonA] = 0;
    if (!(pad.buttons & kBack)) pad.buttons &= uint16_t(~kStart);
    return false;
}

}  // namespace

bool PollsController() { return t_own; }

int KeyboardPort() { return g_keyboard_port; }

void MergePad(input::Pad& pad, const input::Pad& with) {
    pad.connected |= with.connected;
    pad.buttons |= with.buttons;
    for (size_t i = 0; i < std::size(pad.analog); i++) pad.analog[i] = std::max(pad.analog[i], with.analog[i]);
    if (with.lx) pad.lx = with.lx;
    if (with.ly) pad.ly = with.ly;
    if (with.rx) pad.rx = with.rx;
    if (with.ry) pad.ry = with.ry;
}

bool TakePort(int port, input::Pad& pad, bool listens) {
    pad = {};
    if (port < 0 || port >= kPorts) return false;
    std::lock_guard hold(g_lock);
    Follow();
    if (g_stage == Stage::Single) {
        pad = Controller(port);
        // one port more than there are controllers, before anybody plays there: the players' screen opens with as many
        // cards to press A on as there can be players
        pad.connected |= port <= int(std::count(std::begin(g_connected), std::end(g_connected), true));
        return port == 0;
    }
    if (int device = DeviceOn(port); device != kNone) {
        if (device != kKeyboard) pad = Controller(device);
        return device == kKeyboard;
    }
    int free = FreePort();
    if (port == free) {
        for (int i = 0; i < kPorts; i++) {
            if (g_players[i].port != kNone) continue;
            input::Pad own = Controller(i);
            if (own.connected && ComesIn(i, port, own, listens)) {
                pad = own;
                return false;
            }
            MergePad(pad, own);
        }
    }
    int waiting = 0, before = 0;
    for (int i = 0; i < kDevices; i++) waiting += g_players[i].port == kNone && There(i);
    for (int i = free; i < port; i++) before += DeviceOn(i) == kNone;
    pad.connected = before < waiting;
    return port == free && g_players[kKeyboard].port == kNone;
}

void TakeKeys(int port, input::Pad& keys) {
    std::lock_guard hold(g_lock);
    if (g_stage != Stage::Single && g_players[kKeyboard].port == kNone) ComesIn(kKeyboard, port, keys, true);
}

// the runtime sets the motors of the port's own controller next, to left and right
void Rumble(int port, uint16_t& left, uint16_t& right) {
    if (t_own || port < 0 || port >= kPorts) return;
    std::lock_guard hold(g_lock);
    int to = g_stage == Stage::Single ? port : DeviceOn(port);
    if (to != kNone && to != kKeyboard) g_motors[to] = {left, right};
    if (to == port) return;
    if (to != kNone && to != kKeyboard) {
        Own own;
        input::Rumble(to, left, right);
    }
    left = g_motors[port].left;
    right = g_motors[port].right;
}

}  // namespace game
