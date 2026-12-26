#pragma once
#include <cstdint>

// The ANTI-ALIASING and AMBIENT OCCLUSION options (post_fx.cpp), on every renderer. SSAA draws the frame at twice the
// render resolution each way; FXAA and ambient occlusion are passes over the frame.
namespace game {

// in the settings file and, in capitals, the panel
inline constexpr const char* kAntiAliasing[] = {"off", "fxaa", "ssaa"};
enum : uint32_t { kFxaa = 1, kSsaa = 2 };
inline constexpr const char* kAmbientOcclusion[] = {"off", "low", "high"};
inline constexpr const char* kAmbientOcclusionShown[] = {"off", "(gtao) low", "(gtao) high"};  // the panel's: the method too

void StartPostFx();   // before the renderer is made
float Supersample();  // GameInfo::supersample

}  // namespace game
