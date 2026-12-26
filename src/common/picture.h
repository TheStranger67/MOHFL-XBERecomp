#pragma once
#include <cstdint>

#include "app/app.h"

// What the options change in the finished picture, HUD, menus and movies included: GAMMA, BRIGHTNESS, CONTRAST, the
// game's own curve and COLORBLIND MODE. The settings panel stays as it is.
namespace game {

// percent, the ends of the GAMMA, BRIGHTNESS and CONTRAST options
inline constexpr uint32_t kToneLeast = 50, kToneMost = 200;

// in the settings file and, in capitals, the panel
inline constexpr const char* kColorblindModes[] = {"off", "protanopia", "deuteranopia", "tritanopia"};

app::Tone PictureTone();         // GameInfo::tone
bool TitleRamp();                // GameInfo::title_ramp
bool PictureColour(float m[9]);  // GameInfo::frame_colour

}  // namespace game
