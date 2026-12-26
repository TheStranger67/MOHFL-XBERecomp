// The pictures of the game's own RECOMP SETTINGS screen, made from the game's: the paper on the Options screen's wall as
// if lit, its sign with another name, and the BONUS list's paper without its heading and boxes.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>

#include "common/sheet_pictures.h"

namespace game {

namespace {

using namespace sheet;

// as texturedumper names them
constexpr uint64_t kOptionsDesk = 0x444671fbe26c93f3, kBonusPaper = 0x8e91fe07e3bf9991;
constexpr uint64_t kOurs = 0x5EC0A95E77156E75;  // makes a name of our own from either

struct Point {
    float x, y;
};
struct Colour {
    float r, g, b;
};

class Image {
public:
    Image(std::vector<uint32_t>& px, int width, int height) : px_(px), w_(width), h_(height) {}

    Colour At(int x, int y) const {
        uint32_t c = px_[Index(x, y)];
        return {float(c >> 16 & 0xFF), float(c >> 8 & 0xFF), float(c & 0xFF)};
    }
    void Set(int x, int y, Colour c, float alpha = 1) {
        auto byte = [](float v) { return uint32_t(std::clamp(v, 0.0f, 255.0f) + 0.5f); };
        px_[Index(x, y)] = byte(alpha * 255) << 24 | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
    }
    // the part as it is on the picture to where it is painted, with an edge around for the filter
    void Copy(const Part& p) {
        for (int y = -kEdge; y < int(p.cut.h) + kEdge; y++)
            for (int x = -kEdge; x < int(p.cut.w) + kEdge; x++)
                Set(int(p.cut.x) + x, int(p.cut.y) + y, At(std::max(int(p.x) + x, 0), std::max(int(p.y) + y, 0)));
    }
    // `paint` from the texel's place on the picture and its colour there
    template <typename Paint>
    void Change(const Part& p, Paint paint) {
        for (int y = -kEdge; y < int(p.cut.h) + kEdge; y++)
            for (int x = -kEdge; x < int(p.cut.w) + kEdge; x++) {
                int to_x = int(p.cut.x) + x, to_y = int(p.cut.y) + y;
                Set(to_x, to_y, paint(p.x + float(x) + 0.5f, p.y + float(y) + 0.5f, At(to_x, to_y)));
            }
    }

private:
    static constexpr int kEdge = 2;
    size_t Index(int x, int y) const {
        return size_t(std::clamp(y, 0, h_ - 1)) * size_t(w_) + size_t(std::clamp(x, 0, w_ - 1));
    }
    std::vector<uint32_t>& px_;
    int w_, h_;
};

Colour Mix(Colour a, Colour b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

bool Inside(std::span<const Point> corners, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
        Point a = corners[i], b = corners[j];
        if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
}

// how much of the texel around x, y passes
template <typename Test>
float Cover(float x, float y, Test test, float texel = 1) {
    constexpr int kSub = 4;
    auto at = [&](int i) { return ((float(i) + 0.5f) / kSub - 0.5f) * texel; };
    int n = 0;
    for (int i = 0; i < kSub * kSub; i++) n += test(x + at(i % kSub), y + at(i / kSub));
    return float(n) / (kSub * kSub);
}

// a line of text as Windows draws it, how much of each texel it covers; `at` is its baseline's start, or its middle
class Lettering {
public:
    Lettering(int width, int height) : w_(width), h_(height), cover_(size_t(width) * height) {}

    struct Style {
        const wchar_t* face;
        int weight;
        float em;
        UINT align;
    };
    float Draw(std::wstring_view text, Point at, const Style& style) {
        constexpr int kSub = 4;
        HDC dc = CreateCompatibleDC(nullptr);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w_ * kSub, -h_ * kSub, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        SIZE size{};
        if (dc && bitmap) {
            HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
            HFONT font = CreateFontW(-int(style.em * kSub + 0.5f), 0, 0, 0, style.weight, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                     OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, style.face);
            HGDIOBJ old_font = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            SetTextAlign(dc, style.align | TA_BASELINE);
            TextOutW(dc, int(at.x * kSub), int(at.y * kSub), text.data(), int(text.size()));
            GetTextExtentPoint32W(dc, text.data(), int(text.size()), &size);
            GdiFlush();
            const uint32_t* from = static_cast<const uint32_t*>(bits);
            for (int y = 0; y < h_ * kSub; y++)
                for (int x = 0; x < w_ * kSub; x++)
                    if (from[size_t(y) * w_ * kSub + x] & 0xFF)
                        cover_[size_t(y / kSub) * w_ + x / kSub] += 1.0f / (kSub * kSub);
            SelectObject(dc, old_font);
            SelectObject(dc, old_bitmap);
            DeleteObject(font);
        }
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        return float(size.cx) / kSub;
    }
    float At(int x, int y) const {
        if (x < 0 || y < 0 || x >= w_ || y >= h_) return 0;
        return std::min(cover_[size_t(y) * w_ + x], 1.0f);
    }

private:
    int w_, h_;
    std::vector<float> cover_;
};

// ---- the Options screen's desk

// the two sheets on the wall
constexpr Point kFrontSheet[] = {{291.8f, -3}, {350.3f, -3},   {348.6f, 14}, {348.7f, 58},  {349.4f, 81.4f}, {341, 81},
                                 {322, 81.4f}, {306, 83.2f},   {294, 85.4f}, {292.6f, 60}, {290.2f, 18}};
constexpr Point kBackSheet[] = {{349, -3}, {366.8f, -3}, {364.6f, 24}, {362.2f, 42}, {359.2f, 58.6f}, {349, 58.8f}};

// under a lamp, as the game's own lit things on the desk
Colour Lit(Colour c) { return {c.r * 2.95f, c.g * 2.8f - 2, c.b * 2.55f - 4}; }

void DrawDesk(Image& image) {
    image.Copy(kPaper);
    image.Change(kPaper, [](float x, float y, Colour c) {
        auto on = [](float px, float py) { return Inside(kFrontSheet, px, py) || Inside(kBackSheet, px, py); };
        return Mix(c, Lit(c), Cover(x, y, on));
    });
    image.Copy(kSign);
    // the other signs' lettering, on two lines
    constexpr Lettering::Style kStyle{L"Arial", FW_NORMAL, 34, TA_CENTER};
    Lettering words(int(kSign.cut.w), int(kSign.cut.h));
    words.Draw(L"Recomp", {88, 50}, kStyle);
    words.Draw(L"Settings", {88, 87}, kStyle);
    image.Change(kSign, [&](float x, float y, Colour c) {
        return Mix(c, {238, 238, 238}, words.At(int(x - kSign.x), int(y - kSign.y)));
    });
}

// ---- the BONUS list's paper

Colour Average(const Image& image, int x0, int x1, int y0, int y1) {
    Colour sum{};
    int n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++, n++) {
            Colour c = image.At(x, y);
            sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b};
        }
    return {sum.r / float(n), sum.g / float(n), sum.b / float(n)};
}

// The part of the paper without what is printed there: the light goes from one side of it to the other, and the grain
// is that of the paper `beside` it, which is clean. Within `fade` of its edges there is nothing printed, and it goes over
// into the paper as it is.
void CleanPaper(Image& image, const Part& p, int beside, float fade) {
    constexpr int kSide = 6, kBlur = 5;
    int left = int(p.x), right = int(p.x + p.cut.w);
    image.Copy(p);
    image.Change(p, [&](float fx, float fy, Colour as_is) {
        int x = int(fx), y = int(fy);
        float edge = std::min({fx - p.x, p.x + p.cut.w - fx, fy - p.y, p.y + p.cut.h - fy});
        if (edge <= 0) return as_is;
        Colour a = Average(image, left - kSide, left, y - kBlur, y + kBlur + 1);
        Colour b = Average(image, right, right + kSide, y - kBlur, y + kBlur + 1);
        Colour light = Mix(a, b, std::clamp((fx - p.x) / p.cut.w, 0.0f, 1.0f));
        Colour grain = image.At(x + beside, y);
        Colour around = Average(image, x + beside - kBlur, x + beside + kBlur + 1, y - kBlur, y + kBlur + 1);
        Colour clean{light.r + grain.r - around.r, light.g + grain.g - around.g, light.b + grain.b - around.b};
        return Mix(as_is, clean, std::min(edge / fade, 1.0f));
    });
}

// in the ink of the boxes' outlines, with nothing around it for the filter to pick up
template <typename Test>
void DrawMark(Image& image, Cut cut, Test test) {
    constexpr Colour kInk{36, 38, 36};
    constexpr int kAround = 3;
    for (int y = -kAround; y < int(cut.h) + kAround; y++)
        for (int x = -kAround; x < int(cut.w) + kAround; x++)
            image.Set(int(cut.x) + x, int(cut.y) + y, kInk,
                      Cover((float(x) + 0.5f) / kMark, (float(y) + 0.5f) / kMark, test, 1 / kMark));
}

void DrawPaper(Image& image) {
    // clean paper lies to the right of the heading, whose own part is shorter than the new one, and to the left of the
    // boxes
    constexpr float kIn = 2;
    constexpr Part kOldHeading{kHeading.x + kIn, kHeading.y + kIn, {kHeading.cut.x + kIn, kHeading.cut.y + kIn, 100, 36}};
    image.Copy(kHeading);
    CleanPaper(image, kOldHeading, 110, 3);
    CleanPaper(image, kColumns, -150, 8);
    // the game's heading, "Bonus:", has this face, size, ink and line
    constexpr Lettering::Style kStyle{L"Times New Roman", FW_BOLD, 30.7f, TA_LEFT};
    constexpr float kLeft = 85, kBase = 66.2f, kLineTop = 69.7f, kLineBottom = 73.8f;
    constexpr Colour kRed{138, 94, 94};
    Lettering words(int(kHeading.cut.w), int(kHeading.cut.h));
    float width = words.Draw(L"Recomp Settings:", {kLeft - kHeading.x, kBase - kHeading.y}, kStyle);
    image.Change(kHeading, [&](float x, float y, Colour c) {
        float line = Cover(x, y, [&](float px, float py) {
            return px > kLeft && px < kLeft + width - 1 && py > kLineTop && py < kLineBottom;
        });
        return Mix(c, kRed, std::max(line, words.At(int(x - kHeading.x), int(y - kHeading.y))));
    });
    constexpr float kMargin = 0.06f, kThick = 0.13f;
    auto within = [](float x, float y, float edge) { return x > edge && x < 1 - edge && y > edge && y < 1 - edge; };
    DrawMark(image, kBox, [&](float x, float y) { return within(x, y, kMargin) && !within(x, y, kMargin + kThick); });
    // a triangle that points along `d`, `a` across it
    auto head = [](float d, float a) { return d > 0.18f && d < 0.82f && std::abs(a - 0.5f) < (0.82f - d) * 0.62f; };
    DrawMark(image, kLeftMark, [&](float x, float y) { return head(1 - x, y); });
    DrawMark(image, kRightMark, [&](float x, float y) { return head(x, y); });
    DrawMark(image, kUpMark, [&](float x, float y) { return head(1 - y, x); });
    DrawMark(image, kDownMark, [&](float x, float y) { return head(y, x); });
    DrawMark(image, kRule, [&](float x, float y) { return within(x, y, 0); });
}

}  // namespace

uint64_t SheetPicture(uint64_t key) { return key == kOptionsDesk || key == kBonusPaper ? key ^ kOurs : 0; }

bool DrawSheet(uint64_t name, uint32_t width, uint32_t height, std::vector<uint32_t>& bgra) {
    uint64_t key = name ^ kOurs;
    if (!SheetPicture(key) || width != uint32_t(kWidth) || height != uint32_t(kHeight)) return false;
    Image image(bgra, int(width), int(height));
    if (key == kOptionsDesk) DrawDesk(image);
    else DrawPaper(image);
    return true;
}

}  // namespace game
