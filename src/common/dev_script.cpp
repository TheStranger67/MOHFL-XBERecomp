// Drives the port from a text file, for tests: MOHFL_SCRIPT=<file> in the environment. The keys and the mouse then come
// from the lines of that file and not from the player, with the window in the background too. Lines appended while the
// game runs are carried out as they arrive, so a test can look at the screen between two of them:
//   tap <key> [ms]         a key name of keyboard_mouse.cpp, held ms (100)
//   down <key> / up <key>
//   mouse <dx> <dy> [ms]   raw counts, spread over ms (200)
//   cursor <x> <y>         the arrow in the menus, in the window's pixels
//   wheel <notches>        up positive
//   wait <ms>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "common/menu_cursor.h"
#include "core/log.h"

namespace game::script {

namespace {

constexpr int kStepMs = 8;
std::atomic<bool> g_held[256] = {};

void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

void Mouse(int dx, int dy, int ms) {
    int steps = ms / kStepMs > 0 ? ms / kStepMs : 1;
    int sent_x = 0, sent_y = 0;
    for (int i = 1; i <= steps; i++) {
        int x = dx * i / steps, y = dy * i / steps;
        AddMouse(x - sent_x, y - sent_y);
        sent_x = x;
        sent_y = y;
        Sleep(kStepMs);
    }
}

void Run(const std::string& line) {
    std::istringstream in(line);
    std::string what;
    if (!(in >> what)) return;
    LOGR("script: %s", line.c_str());
    if (what == "wait") {
        int ms = 0;
        in >> ms;
        Sleep(ms);
    } else if (what == "mouse") {
        int dx = 0, dy = 0, ms = 200;
        in >> dx >> dy >> ms;
        Mouse(dx, dy, ms);
    } else if (what == "cursor") {
        int x = 0, y = 0;
        in >> x >> y;
        PlaceCursor(x, y);
    } else if (what == "wheel") {
        int notches = 0;
        in >> notches;
        for (; notches > 0; notches--) TurnWheel(1);
        for (; notches < 0; notches++) TurnWheel(-1);
    } else {
        std::string key;
        int ms = 100;
        in >> key >> ms;
        int vk = KeyCode(key);
        if (!vk) {
            LOGE("script: no key is named %s", key.c_str());
            return;
        }
        if (what != "up") {
            g_held[vk & 0xFF] = true;
            MenuPressed(vk == VK_LBUTTON, vk == VK_RBUTTON, 0);
        }
        if (what == "tap") Sleep(ms);
        if (what != "down") g_held[vk & 0xFF] = false;
    }
}

void Follow(const std::string& path) {
    std::streamoff at = 0;
    for (;;) {
        std::ifstream f(path, std::ios::binary);
        f.seekg(at);
        std::string line;
        // a line still being written has no end yet: it waits for the next look
        while (std::getline(f, line) && !f.eof()) {
            at = f.tellg();
            if (!line.empty() && line.back() == '\r') line.pop_back();
            Run(line);
        }
        Sleep(30);
    }
}

const char* Path() {
    static const char* const path = std::getenv("MOHFL_SCRIPT");
    return path && *path ? path : nullptr;
}

}  // namespace

bool On() { return Path() != nullptr; }

bool Down(int vk) { return g_held[vk & 0xFF]; }

void Start() {
    if (!On()) return;
    LOGR("script: input comes from %s", Path());
    std::thread(Follow, std::string(Path())).detach();
}

}  // namespace game::script
