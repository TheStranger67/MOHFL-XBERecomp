// Escape leaves the pause screen, as it opens it. No button does that in the game: A or Start only choose what is
// selected there, which is QUIT as well as CONTINUE.
#include "common/keyboard_mouse.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kPaused = 0x6C;              // byte in the pause screen's object
constexpr uint32_t kNoController = 0x1B9348;    // byte: the pause is for a controller that was pulled out
// the screen's commands, as its CONTINUE gives them: cdecl (command, 0, 0, 0, 0, uint32_t* result)
constexpr uint32_t kCommand = 0x50070, kContinue = 2;

uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00071130);
// the pause screen's frame (this, milliseconds), thiscall, ret 4: it runs in play too, where Start opens the screen
X86_FUNC(sub_00071130) {
    uint32_t screen = ctx.ecx;
    __imp__sub_00071130(ctx, base);
    if (!game::TakeResume() || !Byte(screen + kPaused) || Byte(kNoController)) return;
    ctx.esp -= 16;  // room for the result
    uint32_t result = ctx.esp;
    kernel::CallGuest(ctx, kCommand, {kContinue, 0, 0, 0, 0, result});
    ctx.esp += 16;
}
