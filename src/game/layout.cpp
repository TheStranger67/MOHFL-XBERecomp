// The game's controller layout. Its options offer several (Sharpshooter, Classic MOH and others), each a table of which
// input of the pad does which action, so a key bound to a button would fire in one layout and jump in another. The keys
// for actions press whatever the layout in use has for them instead.
//
// The controller manager (0x1B5B58) reads the pad into a block of bytes a port: 0-7 the button bits, 8-11 the sticks,
// 12-19 the analog buttons and 20-29 pairs of those, one against the other as an axis. The layout it maps them through
// (0x4B9B0) is at +0x24E4, or at +0x24E8 one a port in multiplayer: a header dword, then pairs of 16 bits, action and
// input, up to 0xFFFF.
#include <cstdio>
#include <string>

#include "common/dev_script.h"
#include "common/keyboard_mouse.h"
#include "core/log.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kManager = 0x1B5B58;
constexpr uint32_t kLayout = kManager + 0x24E4, kPortLayouts = kManager + 0x24E8;
constexpr uint32_t kMultiplayer = 0x1B9635;  // byte
constexpr uint32_t kPairMinus = 0x144648, kPairPlus = 0x144654;  // a pair's two inputs, a byte for each pair
constexpr uint32_t kNone = 0xFFFF;
constexpr uint32_t kMaxEntries = 64;
constexpr uint32_t kFirstStick = 8, kFirstAnalog = 12, kFirstPair = 20, kInputs = 30;

uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }

uint32_t Layout(int port) {
    return kernel::R32(Byte(kMultiplayer) ? kPortLayouts + 4 * uint32_t(port) : kLayout);
}

// for tests: each layout the game takes into use
void Trace(uint32_t layout) {
    static uint32_t last = 0;
    uint32_t sum = layout;
    std::string text;
    for (uint32_t i = 0; i < kMaxEntries; i++) {
        uint32_t entry = kernel::R32(layout + 4 + i * 4);
        if ((entry & 0xFFFF) == kNone) break;
        sum = sum * 31 + entry;
        char pair[16];
        std::snprintf(pair, sizeof(pair), " %X=%X", entry & 0xFFFF, entry >> 16);
        text += pair;
    }
    if (sum == last) return;
    last = sum;
    LOGR("layout %08X:%s", layout, text.c_str());
}

}  // namespace

namespace game {

bool PressAction(int port, input::Pad& pad, int action, int direction, int16_t reach) {
    uint32_t layout = Layout(port);
    if (!layout) return false;
    if (script::On()) Trace(layout);
    for (uint32_t i = 0; i < kMaxEntries; i++) {
        uint32_t entry = kernel::R32(layout + 4 + i * 4);
        if ((entry & 0xFFFF) == kNone) break;
        uint32_t in = entry >> 16;
        if ((entry & 0xFFFF) != uint32_t(action) || in == kNone) continue;
        in &= 0xFF;  // two inputs, either of which does: the first
        if (in >= kInputs) break;
        if (in >= kFirstPair) in = Byte((direction < 0 ? kPairMinus : kPairPlus) + in - kFirstPair);
        if (in < kFirstStick) {
            pad.buttons |= uint16_t(1u << in);
        } else if (in < kFirstAnalog) {
            // the game's bytes for the sticks grow to the right and down
            int16_t* const axes[] = {&pad.lx, &pad.ly, &pad.rx, &pad.ry};
            bool vertical = (in - kFirstStick) & 1;
            *axes[in - kFirstStick] = int16_t((vertical ? -direction : direction) * reach);
        } else if (in < kFirstPair) {
            pad.analog[in - kFirstAnalog] = 0xFF;
        }
        break;
    }
    return true;
}

}  // namespace game
