#pragma once
#include <cstdint>
#include <iterator>

#include "app/app.h"

// The aspect ratio option: the shape the picture is shown at, whatever the window's. src/game/widescreen.cpp makes
// the game draw for it.
namespace game {

struct AspectChoice {
    const char* name;  // in the settings file and the panel
    float ratio;
    float menus;                // the shape the menus are stretched to: their own, 4:3, or up to 16:9
    float least = 0, most = 0;  // an output of a shape between these is filled, whatever the ratio
};
inline constexpr float kFourThree = 4.0f / 3.0f;  // the game's own, a 4:3 TV's
inline constexpr float kWide = 16.0f / 9.0f, kUltraWide = 64.0f / 27.0f;
// monitors sold as 21:9 are 2560x1080 (2.37), 3440x1440 (2.39) or 3840x1600 (2.40)
inline constexpr AspectChoice kAspects[] = {{"4:3", kFourThree, kFourThree},
                                            {"16:9", kWide, kFourThree},
                                            {"16:9 fill", kWide, kWide},
                                            {"21:9", kUltraWide, kFourThree, 2.3f, 2.45f},
                                            {"21:9 fill", kUltraWide, kWide, 2.3f, 2.45f}};
inline constexpr uint32_t kAspectCount = uint32_t(std::size(kAspects));

float Aspect();  // any thread: the chosen ratio
// the share of the frame's width a 4:3 picture takes, 1 at 4:3
inline float Narrow() { return kFourThree / Aspect(); }
float PausePoint(float x);  // from a place across a 4:3 picture in the middle, of 640, to the pause screen's
float MenuShape();  // the game's thread: the shape of the screen that is up, the menus' or the pause's, which stays 4:3

// The FIELD OF VIEW option (src/game/field_of_view.cpp): the angle from one side of the picture to the other, in degrees.
inline constexpr float kNormalView = 35.0f;  // the game's, from the middle to a side of a 4:3 picture, when not zooming
inline constexpr uint32_t kLeastView = 70, kWidestView = 120;
float GameView();  // the game's own at the chosen aspect ratio: 70, 86, 102

// GameInfo::screen_draw
uint32_t ScreenDraw(uint8_t* vertices, uint32_t count, uint32_t stride, uint32_t width, uint32_t height,
                    const app::ScreenArea& view, bool textured, app::ScreenArea black[2]);

}  // namespace game
