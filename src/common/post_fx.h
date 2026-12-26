#pragma once
#include <cstdint>

// The ANTI-ALIASING and AMBIENT OCCLUSION options (post_fx.cpp), on every renderer. SSAA draws the frame at twice the
// render resolution each way, MSAA with several samples a pixel; FXAA and ambient occlusion are passes over the frame.
namespace game {

// in the settings file and, in capitals, the panel
inline constexpr const char* kAntiAliasing[] = {"off", "fxaa", "msaa 2x", "msaa 4x", "msaa 8x", "ssaa"};
enum : uint32_t { kFxaa = 1, kMsaa2, kMsaa4, kMsaa8, kSsaa };
inline constexpr const char* kAmbientOcclusion[] = {"off", "low", "high"};
inline constexpr const char* kAmbientOcclusionShown[] = {"off", "(gtao) low", "(gtao) high"};  // the panel's: the method too

void StartPostFx();   // before the renderer is made
float Supersample();  // GameInfo::supersample
uint32_t Msaa();      // GameInfo::msaa

}  // namespace game
