#pragma once
#include <cstdint>
#include <map>
#include <string>

// the port's own settings, in the settings file through app::kGame.options and the load and save hooks; the F10
// panel (menu.cpp) changes them while the game runs
namespace game {

struct Options {
    bool mouse_look = true;            // the mouse aims (src/game/mouse_aim.cpp), the cursor hides in play
    uint32_t mouse_sensitivity = 100;  // percent, shown as 1.0
    bool invert_mouse = false;         // moving the mouse up looks down
    bool menu_mouse = true;            // an arrow in the game's menus (common/menu_cursor.h, src/game/menu_mouse.cpp)
    bool pad_panel_combo = true;       // Back + Start on a controller opens the settings panel
    uint32_t button_prompts = 0;       // an index in kButtonPrompts (common/prompts.h); a name in the file
    bool garand_reload = false;        // the M1 Garand reloads a clip partly used (src/game/fire.cpp)
    bool quick_tap_fire = false;       // a new press fires at the weapon's own rate (src/game/fire.cpp)
    bool aim_down_sights = false;      // aiming brings the weapon's sights to the middle (src/game/ads.cpp)
    bool walk_while_aiming = false;    // aiming does not stop the player (src/game/aim_walk.cpp)
    uint32_t aspect = 1;               // the picture's shape, an index in kAspects (common/aspect.h); a name in the file
    uint32_t field_of_view = 0;        // degrees (common/aspect.h); the game's own at 0
    bool double_distance = false;      // the levels are drawn and their fog lies twice as far (src/game/draw_distance.cpp)
    uint32_t anti_aliasing = 0;        // an index in kAntiAliasing (common/post_fx.h); a name in the file
    uint32_t ambient_occlusion = 0;    // an index in kAmbientOcclusion (common/post_fx.h); a name in the file
    uint32_t gamma = 100;              // percent, brighter above 100, the shadows most (common/picture.h)
    uint32_t brightness = 100;         // percent of the picture's own
    uint32_t contrast = 100;           // percent of the picture's own
    bool fps_counter = false;          // the frame rate in the window's corner (menu.cpp)
    bool xbox_contrast = true;         // the game's own contrast curve, its gamma ramp, which darkens the shadows
    uint32_t colorblind_mode = 0;      // an index in kColorblindModes (common/picture.h); a name in the file
    std::map<std::string, std::string> keys;  // action id to key names, absent is the default
};
Options& Opt();

}  // namespace game
