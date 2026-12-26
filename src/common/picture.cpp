#include "common/picture.h"

#include <algorithm>
#include <iterator>

#include "common/options.h"

namespace game {

namespace {

// An eye without one of the three kinds of cones misses a part of each colour: the colour less what such an eye sees of
// it. Most of that part lies in red for a protanope and a deuteranope and in blue for a tritanope. It comes back where
// the eye does see it, `shift` of it in red, green and blue. Greys have no such part and stay.
//
// `seen` is the row of that channel in the simulation matrices of Machado, Oliveira and Fernandes, "A Physiologically-based
// Model for Simulation of Color Vision Deficiency" (2009), severity 1. The shifts were chosen on the colours of the game's
// levels and menus and of the compass' health ring: apart for such an eye, and else as little changed as it takes.
struct Vision {
    int channel;
    float seen[3];
    float shift[3];
};
constexpr Vision kVisions[] = {
    {0, {0.152286f, 1.052583f, -0.204868f}, {0, 0.15f, 1.0f}},   // protanopia
    {0, {0.367322f, 0.860646f, -0.227968f}, {0, 0.05f, 1.3f}},   // deuteranopia
    {2, {0.004733f, 0.691367f, 0.303900f}, {0, -0.15f, 1.2f}},  // tritanopia
};
static_assert(std::size(kVisions) + 1 == std::size(kColorblindModes));

float Part(uint32_t percent) { return float(std::clamp(percent, kToneLeast, kToneMost)) / 100; }

}  // namespace

app::Tone PictureTone() { return {Part(Opt().gamma), Part(Opt().brightness), Part(Opt().contrast)}; }

bool TitleRamp() { return Opt().xbox_contrast; }

bool PictureColour(float m[9]) {
    uint32_t mode = Opt().colorblind_mode;
    if (!mode || mode > std::size(kVisions)) return false;
    const Vision& v = kVisions[mode - 1];
    for (int to = 0; to < 3; to++)
        for (int from = 0; from < 3; from++)
            m[to * 3 + from] = float(to == from) + v.shift[to] * (float(from == v.channel) - v.seen[from]);
    return true;
}

}  // namespace game
