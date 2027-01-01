// The wait at the start. The game has the console look for controllers and gives it 0.6 s to find them. Here they are
// read at once, and one that turns up later is as good as plugged in then. Coming back from a level starts the game
// anew (a quick reboot on the Xbox): there the wait would be most of the time it takes.
#include "xdk/hle.h"

namespace {
constexpr uint32_t kAfterDevices = 0xA9503;  // where the game goes on after that Sleep
}

X86_EXTERN_FUNC(__imp__sub_000AB27D);
// Sleep(ms)
X86_FUNC(sub_000AB27D) {
    if (kernel::R32(ctx.esp) == kAfterDevices) kernel::W32(ctx.esp + 4, 0);
    __imp__sub_000AB27D(ctx, base);
}
