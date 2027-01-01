// The split screen multiplayer: when it is on, for the controllers (common/controllers.cpp).
#include "game/multiplayer.h"

#include <atomic>

#include "common/controllers.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kMatch = 0x2FB844;             // not 0: the level to be played, or in play, is a match
constexpr uint32_t kInMatch = 0x1B9635;           // byte: so is the level that is loaded
constexpr uint32_t kPlayers = 0x147C94;           // how many of them
constexpr uint32_t kJoin = 40, kReport = 42;      // the front end's screens: the players, the match's options, its result
constexpr uint32_t kFirstCard = 65, kCardElements = 68;  // the players' screen's "Press A to join", an element for each
constexpr int kNone = -1;
std::atomic<int> g_screen{kNone};       // the front end's last one; none in play
std::atomic<uint32_t> g_asking{0};      // AsksToJoin, a bit for each port
bool g_quarter = false;            // PauseInQuarter

// the pause screen's CONTINUE and QUIT take the keys, not the question that follows
bool PauseChooses() {
    constexpr uint32_t kElement = 1;
    uint32_t entry = screens::Current(screens::kPauseHolder);
    uint32_t data = entry && screens::R16(entry + 2) == screens::kPauseId ? kernel::R32(entry + 8) : 0;
    if (!data || kernel::R32(data) <= kElement) return false;
    uint32_t state = kernel::R32(kernel::R32(data + 4) + screens::kElementSize * kElement);
    return kernel::R32(state) && kernel::R32(state + screens::kActive);
}

// the players' screen's cards that wait for somebody, or for a controller
uint32_t Asking(uint32_t entry) {
    uint32_t data = kernel::R32(entry + 8), asking = 0;
    for (uint32_t port = 0; data && port < 4; port++) {
        uint32_t element = kFirstCard + kCardElements * port;
        if (kernel::R32(data) <= element) break;
        uint32_t state = kernel::R32(kernel::R32(data + 4) + screens::kElementSize * element);
        if (kernel::R32(state + screens::kActive)) asking |= 1u << port;
    }
    return asking;
}

}  // namespace

bool multiplayer::InMatch() { return screens::R8(kInMatch) != 0; }
bool multiplayer::PauseInQuarter() { return g_quarter; }

void multiplayer::Frame(uint32_t holder) {
    if (holder == screens::kPauseHolder) {
        g_screen = kNone;
        g_quarter = InMatch() && kernel::R32(kPlayers) > 2 && screens::R8(screens::kPaused) && PauseChooses();
    } else {
        uint32_t entry = screens::Current(holder);
        if (entry) g_screen = int(screens::R16(entry + 2));
        g_asking = entry && screens::R16(entry + 2) == kJoin ? Asking(entry) : 0;
    }
}

game::Stage game::GameStage() {
    int screen = g_screen;
    if (screen == int(kJoin)) return Stage::Joining;
    bool several = screen == kNone ? kernel::R32(kMatch) != 0 : screen > int(kJoin) && screen <= int(kReport);
    return several ? Stage::Multiplayer : Stage::Single;
}

bool game::AsksToJoin(int port) { return g_asking >> port & 1; }
