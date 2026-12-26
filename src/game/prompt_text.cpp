// The game's words changed: the text library gets the changed line wherever the game measures or draws one, so it is
// centred as it reads. The game's own text stays.
// - the keys in place of the buttons, "Press ESC to View Objectives"; the buttons come back with a controller;
// - the warning while a game is saved, loaded or deleted speaks of the game, not of the console.
#include <cstring>
#include <string>
#include <string_view>

#include "common/prompts.h"
#include "xdk/hle.h"

namespace {

bool Changed(const char* text, std::string& out) {
    constexpr std::string_view kConsole = "turn off your Xbox console", kGame = "close your game";
    if (const char* at = std::strstr(text, kConsole.data())) {
        out.assign(text, at);
        out.append(kGame).append(at + kConsole.size());
        return true;
    }
    return game::KeyText(text, out);
}

// runs `game`, a cdecl function of `count` arguments, with the text in its argument `at` changed
template <typename Function>
void WithChanges(X86Context& ctx, uint8_t* base, uint32_t count, uint32_t at, Function game) {
    uint32_t esp = ctx.esp, text = kernel::R32(esp + 4 + 4 * at);
    std::string changed;
    if (!text || !Changed(static_cast<const char*>(kernel::HostPtr(text)), changed)) {
        game(ctx, base);
        return;
    }
    // the line and a second call frame under the caller's
    uint32_t line = (esp - uint32_t(changed.size()) - 1) & ~15u;
    std::memcpy(kernel::HostPtr(line), changed.c_str(), changed.size() + 1);
    uint32_t frame = line - 4 * (count + 1);
    for (uint32_t i = 0; i <= count; i++) kernel::W32(frame + 4 * i, kernel::R32(esp + 4 * i));
    kernel::W32(frame + 4 + 4 * at, line);
    ctx.esp = frame;
    game(ctx, base);
    ctx.esp = esp + 4;  // past the return address
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_0009A810);
// draws text: font, x, y, text
X86_FUNC(sub_0009A810) { WithChanges(ctx, base, 4, 3, __imp__sub_0009A810); }

X86_EXTERN_FUNC(__imp__sub_0009A820);
// measures text: font, text, float* left, top, right, bottom
X86_FUNC(sub_0009A820) { WithChanges(ctx, base, 6, 1, __imp__sub_0009A820); }
