#pragma once
#include <cstdint>
#include <string>
#include <vector>

// The BUTTON PROMPTS option (prompts.cpp): the game names the controller's buttons, in pictures and in words. While the
// keyboard and mouse play they are the keys bound to the same actions.
namespace game {

// in the settings file and, in capitals, the panel; auto follows what was last touched
inline constexpr const char* kButtonPrompts[] = {"auto", "keyboard", "controller"};
enum : uint32_t { kPromptsKeyboard = 1, kPromptsController = 2 };

// any thread: a key, a mouse button or the mouse was used, or a controller was
void NoteKeyboard();
void NoteController();
void NoteControllers(bool any);  // one is connected

// `text` with the keys in place of the buttons it names, into `out`; false when it names none or the buttons stay
bool KeyText(const char* text, std::string& out);

// GameInfo::stand_ins, stand_in and draw_stand_in, the render thread's
uint32_t PromptPictures();
uint64_t PromptPicture(uint64_t key, uint32_t width, uint32_t height);
bool DrawPrompt(uint64_t name, uint32_t& width, uint32_t& height, std::vector<uint32_t>& bgra);

}  // namespace game
