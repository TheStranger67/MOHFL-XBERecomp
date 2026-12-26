// The keys in place of the controller's buttons, while the keyboard and mouse play. The game's button pictures are
// textures: the renderer asks here for each one it draws (GameInfo::stand_in) and gets a key's picture, drawn for the
// size it has on the screen. The mission journal's pages have the buttons painted on them, which are painted over. The
// words are changed where the game draws its text (src/game/prompt_text.cpp).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string_view>
#include <unordered_map>

#include "app/app.h"
#include "common/keyboard_mouse.h"
#include "common/options.h"
#include "common/prompts.h"

namespace game {

namespace {

// Which device

enum : int { kUntouched, kKeyboard, kController };
std::atomic<int> g_device{kUntouched};
std::atomic<bool> g_controllers{false};

bool KeysShown() {
    if (Opt().button_prompts == kPromptsKeyboard) return true;
    if (Opt().button_prompts == kPromptsController) return false;
    return !g_controllers || g_device == kKeyboard;
}

// Names

struct KeyName {
    const char* key;   // MainKey
    const char* cap;   // on a key's picture
    const char* word;  // in a sentence, null for the capitals of key
};
constexpr KeyName kKeyNames[] = {
    {"LMB", "", "LEFT MOUSE BUTTON"}, {"RMB", "", "RIGHT MOUSE BUTTON"}, {"MMB", "", "MIDDLE MOUSE BUTTON"},
    {"Mouse4", "", "MOUSE 4"}, {"Mouse5", "", "MOUSE 5"},
    {"Wheel Up", "", "MOUSE WHEEL UP"}, {"Wheel Down", "", "MOUSE WHEEL DOWN"},
    {"Up", "", "UP ARROW"}, {"Down", "", "DOWN ARROW"}, {"Left", "", "LEFT ARROW"}, {"Right", "", "RIGHT ARROW"},
    {"Escape", "ESC", "ESC"}, {"Backspace", "BKSP", nullptr}, {"CapsLock", "CAPS", "CAPS LOCK"},
    {"Insert", "INS", nullptr}, {"Delete", "DEL", nullptr}, {"PageUp", "PGUP", "PAGE UP"},
    {"PageDown", "PGDN", "PAGE DOWN"}, {"NumpadPlus", "NUM+", "NUMPAD PLUS"}, {"NumpadMinus", "NUM-", "NUMPAD MINUS"},
    {"NumpadStar", "NUM*", "NUMPAD STAR"}, {"NumpadSlash", "NUM/", "NUMPAD SLASH"},
    {"NumpadPeriod", "NUM.", "NUMPAD PERIOD"}, {"Backtick", "`", nullptr}, {"Minus", "-", nullptr},
    {"Equals", "=", nullptr}, {"LBracket", "[", "LEFT BRACKET"}, {"RBracket", "]", "RIGHT BRACKET"},
    {"Backslash", "\\", nullptr}, {"Semicolon", ";", nullptr}, {"Quote", "'", nullptr}, {"Comma", ",", nullptr},
    {"Period", ".", nullptr}, {"Slash", "/", nullptr},
};
constexpr std::string_view kNumpad = "Numpad";

const KeyName* Named(const std::string& key) {
    for (const KeyName& n : kKeyNames)
        if (key == n.key) return &n;
    return nullptr;
}

std::string Capitals(std::string s) {
    for (char& c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

std::string CapOf(const std::string& key) {
    if (const KeyName* n = Named(key)) return n->cap;
    if (key.starts_with(kNumpad)) return "NUM" + key.substr(kNumpad.size());
    return Capitals(key);
}

std::string WordOf(const std::string& key) {
    if (const KeyName* n = Named(key); n && n->word) return n->word;
    if (key.starts_with(kNumpad)) return "NUMPAD " + key.substr(kNumpad.size());
    return Capitals(key);
}

// Words

// a button the game's text names, after the words that tell it from the same word elsewhere, and its action
struct Word {
    const char* before;
    const char* button;
    const char* action;
};
constexpr Word kWords[] = {
    {"Press ", "START button", "pause"},   {"Press ", "BACK button", "objectives"},
    {"Press ", "ACTION", "action"},        {"Press ", "CROUCH", "crouch"},
    {"Use ", "AIM", "aim"},                {"ress ", "A to continue", "action"},
    {"Use ", "Directional Pad", nullptr},  // the sniper scope's zoom, on two of its ends
};
constexpr std::string_view kToContinue = " to continue";
constexpr std::string_view kMouseButton = " MOUSE BUTTON", kMouse = " MOUSE";
constexpr size_t kLine = 52;  // the letters of the in game messages' font that fit across a 4:3 screen
constexpr std::string_view kArrow = " ARROW";

std::string ZoomKeys() {
    std::string in = MainKey("dpad_up"), out = MainKey("dpad_down");
    if (in.empty() || out.empty()) return {};
    in = WordOf(in), out = WordOf(out);
    // UP / DOWN ARROW, not UP ARROW / DOWN ARROW
    if (in.ends_with(kArrow) && out.ends_with(kArrow)) in.resize(in.size() - kArrow.size());
    return in + " / " + out;
}

// Pictures

using Colour = uint32_t;  // 0xRRGGBB
constexpr Colour kOutline = 0x15140F, kSide = 0x8D8976, kFaceTop = 0xF6F3E8, kFaceBottom = 0xDAD5C3, kInk = 0x24221B;
constexpr Colour kLitTop = 0xFFDF86, kLitBottom = 0xE2A32C;
constexpr int kSub = 4;  // samples a pixel, each way

struct Point {
    float x, y;
};

// a picture being drawn, in units of its own that its pixels divide
class Canvas {
public:
    Canvas(uint32_t width, uint32_t height, float units_x, float units_y)
        : w_(int(width) * kSub), h_(int(height) * kSub), sx_(w_ / units_x), sy_(h_ / units_y), px_(size_t(w_) * h_) {}

    template <typename Inside>
    void Fill(Point lo, Point hi, Colour top, Colour bottom, Inside inside) {
        int x0 = std::max(0, int(lo.x * sx_)), x1 = std::min(w_, int(hi.x * sx_) + 1);
        int y0 = std::max(0, int(lo.y * sy_)), y1 = std::min(h_, int(hi.y * sy_) + 1);
        for (int y = y0; y < y1; y++) {
            float uy = (y + 0.5f) / sy_;
            Colour c = Mix(top, bottom, std::clamp((uy - lo.y) / (hi.y - lo.y), 0.0f, 1.0f));
            for (int x = x0; x < x1; x++)
                if (inside(Point{(x + 0.5f) / sx_, uy})) px_[size_t(y) * w_ + x] = kSet | c;
        }
    }
    void Box(Point lo, Point hi, float r, Colour top, Colour bottom) {
        Fill(lo, hi, top, bottom, [&](Point p) { return InBox(p, lo, hi, r); });
    }
    void Box(Point lo, Point hi, float r, Colour c) { Box(lo, hi, r, c, c); }
    void Triangle(Point a, Point b, Point c, Colour colour) {
        auto side = [](Point p, Point q, Point r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
        Point lo{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y})};
        Point hi{std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y})};
        Fill(lo, hi, colour, colour, [&](Point p) {
            float d = side(a, b, p), e = side(b, c, p), f = side(c, a, p);
            return (d >= 0 && e >= 0 && f >= 0) || (d <= 0 && e <= 0 && f <= 0);
        });
    }
    void Text(const std::string& text, Point middle, float width, float height, Colour c);

    // onto `out`, a picture `stride` pixels wide, from its pixel x, y
    void Put(std::vector<uint32_t>& out, uint32_t stride, uint32_t x, uint32_t y) const {
        for (int py = 0; py < h_ / kSub; py++)
            for (int px = 0; px < w_ / kSub; px++) {
                uint32_t& to = out[size_t(y + py) * stride + x + px];
                to = Over(px, py, to);
            }
    }

    static bool InBox(Point p, Point lo, Point hi, float r) {
        if (p.x < lo.x || p.x > hi.x || p.y < lo.y || p.y > hi.y) return false;
        float dx = std::max({lo.x + r - p.x, p.x - (hi.x - r), 0.0f});
        float dy = std::max({lo.y + r - p.y, p.y - (hi.y - r), 0.0f});
        return dx * dx + dy * dy <= r * r;
    }

private:
    static constexpr uint32_t kSet = 0xFF000000;

    static Colour Mix(Colour a, Colour b, float t) {
        Colour out = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            float x = float((a >> shift) & 0xFF), y = float((b >> shift) & 0xFF);
            out |= Colour(x + (y - x) * t + 0.5f) << shift;
        }
        return out;
    }

    // one pixel of the drawing over `under`, 0xAARRGGBB: opaque there stays opaque
    uint32_t Over(int px, int py, uint32_t under) const {
        uint32_t sum[3] = {}, count = 0;
        for (int i = 0; i < kSub * kSub; i++) {
            uint32_t s = px_[size_t(py * kSub + i / kSub) * w_ + px * kSub + i % kSub];
            if (!s) continue;
            count++;
            for (int k = 0; k < 3; k++) sum[k] += (s >> (8 * k)) & 0xFF;
        }
        constexpr uint32_t kAll = kSub * kSub;
        uint32_t below = under >> 24 ? kAll - count : 0;  // nothing there: the drawing's own colour to its edge
        uint32_t weight = count + below;
        if (!weight) return kOutline;
        uint32_t out = std::max(count * 0xFF / kAll, under >> 24) << 24;
        for (int k = 0; k < 3; k++) out |= (sum[k] + below * ((under >> (8 * k)) & 0xFF)) / weight << (8 * k);
        return out;
    }

    int w_, h_;
    float sx_, sy_;  // samples a unit
    std::vector<uint32_t> px_;  // 0 or kSet and the colour
};

// `text` in capitals around `middle`, `height` tall and no more than `width` wide: narrower letters, then smaller ones
void Canvas::Text(const std::string& text, Point middle, float width, float height, Colour c) {
    constexpr float kCapital = 0.716f;     // a capital's part of Arial's height
    constexpr float kNarrowest = 0.72f;
    int room = int(width * sx_);
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w_, -h_, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dc && bitmap) {
        HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
        auto font = [](float tall, int wide) {
            return CreateFontW(-int(tall / kCapital + 0.5f), wide, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                               OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Arial");
        };
        float tall = height * sy_, stretch = sx_ / sy_;
        // the letters' own width at this height, then what the room leaves of it
        HFONT f = font(tall, 0);
        HGDIOBJ old_font = SelectObject(dc, f);
        SIZE size{};
        TEXTMETRICW metrics{};
        GetTextExtentPoint32A(dc, text.c_str(), int(text.size()), &size);
        GetTextMetricsW(dc, &metrics);
        float fit = size.cx ? std::min(1.0f, room / (size.cx * stretch)) : 1.0f;
        float narrow = std::max(fit, kNarrowest);
        tall *= fit / narrow;
        int wide = std::max(1, int(metrics.tmAveCharWidth * stretch * fit));
        SelectObject(dc, old_font);
        DeleteObject(f);
        f = font(tall, wide);
        SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        SetTextAlign(dc, TA_CENTER | TA_BASELINE);
        TextOutA(dc, int(middle.x * sx_), int(middle.y * sy_ + tall / 2), text.c_str(), int(text.size()));
        GdiFlush();
        const uint32_t* from = static_cast<const uint32_t*>(bits);
        for (size_t i = 0; i < px_.size(); i++)
            if (from[i] & 0xFF) px_[i] = kSet | c;
        SelectObject(dc, old_font);
        SelectObject(dc, old_bitmap);
        DeleteObject(f);
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
}

// an arrow's head around `middle`, `r` from it to the point; dx, dy the way it points
void ArrowHead(Canvas& c, Point middle, float r, int dx, int dy, Colour colour) {
    Point tip{middle.x + dx * r, middle.y + dy * r};
    Point tail{middle.x - dx * r * 0.7f, middle.y - dy * r * 0.7f};
    c.Triangle(tip, {tail.x + dy * r, tail.y + dx * r}, {tail.x - dy * r, tail.y - dx * r}, colour);
}

bool Arrow(const std::string& key, int& dx, int& dy) {
    dx = (key == "Right") - (key == "Left");
    dy = (key == "Down") - (key == "Up");
    return dx || dy;
}

// what a key says, in the box of its face
void Legend(Canvas& c, const std::string& key, Point lo, Point hi) {
    Point middle{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
    float w = hi.x - lo.x, h = hi.y - lo.y;
    int dx, dy;
    if (Arrow(key, dx, dy)) {
        ArrowHead(c, middle, h * 0.32f, dx, dy, kInk);
        return;
    }
    if (key == "Enter") {
        // down from the top right, then left to an arrow's head
        float t = h * 0.07f, right = middle.x + w * 0.28f, y = middle.y + h * 0.14f;
        c.Box({right - 2 * t, middle.y - h * 0.32f}, {right, y + t}, 0, kInk);
        c.Box({middle.x - w * 0.12f, y - t}, {right, y + t}, 0, kInk);
        ArrowHead(c, {middle.x - w * 0.16f, y}, h * 0.24f, -1, 0, kInk);
        return;
    }
    std::string cap = CapOf(key);
    // a letter stands larger than a word
    c.Text(cap, middle, w * 0.9f, h * (cap.size() == 1 ? 0.62f : 0.46f), kInk);
}

// a key seen from above, `edge` its outline's width
void KeyCap(Canvas& c, const std::string& key, Point lo, Point hi, float edge, bool lit = false) {
    float r = (hi.x - lo.x) * 0.17f;
    c.Box(lo, hi, r, kOutline);
    Point side_lo{lo.x + edge, lo.y + edge}, side_hi{hi.x - edge, hi.y - edge};
    c.Box(side_lo, side_hi, r * 0.85f, kSide);
    Point face_lo{side_lo.x + edge, side_lo.y + edge * 0.6f}, face_hi{side_hi.x - edge, side_hi.y - edge * 2.4f};
    c.Box(face_lo, face_hi, r * 0.75f, lit ? kLitTop : kFaceTop, lit ? kLitBottom : kFaceBottom);
    Legend(c, key, face_lo, face_hi);
}

bool Mouse(const std::string& key) {
    return key == "LMB" || key == "RMB" || key == "MMB" || key.starts_with("Mouse") || key.starts_with("Wheel");
}

// a mouse from above with the button that is meant lit, in the box a key would have
void MousePicture(Canvas& c, const std::string& key, Point lo, Point hi, float edge) {
    float mid = (lo.x + hi.x) / 2, half = (hi.x - lo.x) * 0.36f, h = hi.y - lo.y;
    Point out_lo{mid - half, lo.y}, out_hi{mid + half, hi.y};
    Point in_lo{out_lo.x + edge, out_lo.y + edge}, in_hi{out_hi.x - edge, out_hi.y - edge};
    float r = half * 0.95f, split = lo.y + h * 0.44f, gap = edge * 0.45f;
    c.Box(out_lo, out_hi, r, kOutline);
    c.Box(in_lo, in_hi, r - edge, kFaceTop, kFaceBottom);
    for (int right = 0; right < 2; right++) {
        if (key != (right ? "RMB" : "LMB")) continue;
        c.Fill(in_lo, {in_hi.x, split}, kLitTop, kLitBottom, [&](Point p) {
            return Canvas::InBox(p, in_lo, in_hi, r - edge) && (right ? p.x > mid : p.x < mid);
        });
    }
    c.Box({mid - gap, in_lo.y}, {mid + gap, split}, 0, kOutline);
    c.Box({in_lo.x, split - gap}, {in_hi.x, split + gap}, 0, kOutline);
    bool up = key == "Wheel Up", down = key == "Wheel Down", wheel = up || down || key == "MMB";
    float wide = half * 0.24f, top = lo.y + h * 0.13f, bottom = lo.y + h * 0.36f;
    c.Box({mid - wide - edge * 0.7f, top - edge * 0.7f}, {mid + wide + edge * 0.7f, bottom + edge * 0.7f}, wide, kOutline);
    c.Box({mid - wide, top}, {mid + wide, bottom}, wide, wheel ? kLitTop : kSide, wheel ? kLitBottom : kSide);
    Point body{mid, (split + in_hi.y) / 2};
    if (up || down) ArrowHead(c, body, h * 0.13f, 0, up ? -1 : 1, kInk);
    if (key.starts_with("Mouse")) c.Text(key.substr(5), body, half, h * 0.24f, kInk);
}

void ButtonPicture(Canvas& c, const std::string& key, Point lo, Point hi, float edge) {
    if (Mouse(key)) MousePicture(c, key, lo, hi, edge);
    else KeyCap(c, key, lo, hi, edge);
}

// The game's button pictures

// what a texture shows
enum class Kind : uint8_t {
    Button,  // one button, in the top left 40 of 64 units
    Pad,     // the directional pad, in the top left 26 of 32, `lit` the end that is pressed
    PadEnd,  // that end alone, lit, which the game blinks over the pad's own picture
    Page,    // a page of the mission journal, 640 by 448 of its 1024 by 512, with A and B painted on
};
enum : int8_t { kNoEnd = -1, kUp, kDown, kLeft, kRight, kEnds };
constexpr const char* kEndActions[kEnds] = {"dpad_up", "dpad_down", "dpad_left", "dpad_right"};

struct Glyph {
    uint64_t texture;  // the name texturedumper has for it
    Kind kind;
    const char* action = nullptr;
    int8_t lit = kNoEnd;
};
// the same in the menus and in every level. A, B, Y and X go by the PlayStation's buttons in the game's files; the
// B button's menu key is the pause key
constexpr Glyph kGlyphs[] = {
    {0xabd591ae330a1612, Kind::Button, "action"},   {0x8b2dc7d2019ad1da, Kind::Button, "pause"},
    {0x97fc47305370aafd, Kind::Button, "jump"},     {0xe169bea73f2152a6, Kind::Button, "reload"},
    {0xb93783d7d4af8381, Kind::Pad},                {0xa96027a559804bbb, Kind::Pad, nullptr, kUp},
    {0xfab4a2273458b8be, Kind::Pad, nullptr, kDown}, {0xc0a8f37df1ef2cca, Kind::Pad, nullptr, kLeft},
    {0x98d537ad5a5746fd, Kind::Pad, nullptr, kRight}, {0xccc233d0233a0654, Kind::PadEnd, nullptr, kUp},
    {0x7d138e7e0bdb13b1, Kind::PadEnd, nullptr, kDown}, {0x0d64199d4b423ff5, Kind::PadEnd, nullptr, kLeft},
    {0x0e40b69c61520a47, Kind::PadEnd, nullptr, kRight},
};
constexpr uint32_t kPageWidth = 1024, kPageHeight = 512;
constexpr uint64_t kPages[] = {
    0x0c3db66679619c8c, 0x11dec6b00016b4da, 0x1d92e1c763f8faae, 0x23f5de9f68678b97, 0x2721a33ce7ad3fd3,
    0x2924f726c7998ebe, 0x2db0ec94380d7b3e, 0x2fed8247411abf78, 0x31ab8fca2db577ef, 0x335ef67beb7912f2,
    0x37f0155c4c830320, 0x3994ad7e0a415698, 0x3b50fbed3727e7e7, 0x46ddb955f69567d7, 0x47c6acdcaa45777f,
    0x4dec3b1835278901, 0x58ed92f2bec6dbc7, 0x5b13424f9e6ba800, 0x5c738dd0f6c46119, 0x624df30525ecad06,
    0x6572be3cb2488208, 0x6b6c1a012bb22c5c, 0x7d150faad6833bbe, 0x7f489a665eff2d13, 0x83f79ed5a8b512e9,
    0x84a474b723ac121d, 0x85cca69ce55580ee, 0xa0eaeda90edff349, 0xa8e0953af56579fd, 0xae6dbd9e0c63e4a9,
    0xb2b8a3f22f841ada, 0xb5fdae6d6dd5be12, 0xb67802e75579733e, 0xbea1c0000a7242bd, 0xc2adf8e32d949e88,
    0xd1010e6b6119d417, 0xd157d4de87ed3219, 0xd337e75e7d594739, 0xd447f6c70df2d101, 0xd8e8ca1cd591a004,
    0xdc6be37e0c508011, 0xe26ec23fff69b951, 0xe8bd88e7b838cdb7, 0xee3fbc01a89f173b, 0xf2c3a4acdb25ad9c,
    0xf35be6ab29dd7702, 0xf3639397156c9779, 0xf76d82d836d134da, 0xf852c50588adb883, 0xfc0775314289f1b0,
    0xfdb076b4176508b3, 0xff5e81d26dfbd894,
};
static_assert(std::is_sorted(std::begin(kPages), std::end(kPages)));
constexpr Glyph kPage{0, Kind::Page};

// the keys drawn, the render thread's; PromptPictures takes them from the bindings once a frame
struct Keys {
    bool shown = false;
    int height = 0;  // the frame's, in pixels
    std::string button[std::size(kGlyphs)];
    std::string end[kEnds];
    std::string select, back;  // the journal's
    bool operator==(const Keys&) const = default;
};
Keys g_keys;
uint32_t g_version = 0;
std::unordered_map<uint64_t, const Glyph*> g_named;  // PromptPicture's answers

// the game's picture is 480 lines
constexpr uint32_t kLines = 480;

// pixels in a texture's unit, so that the screen has about one for each: `lines` is how many of the game's 480 a unit takes
uint32_t Fineness(float lines, uint32_t most) {
    return std::clamp(uint32_t(std::ceil(g_keys.height * lines / kLines)), 1u, most);
}

uint64_t Mixed(uint64_t h, std::string_view s) {
    for (char c : s) h = (h ^ uint8_t(c)) * 0x100000001B3;
    return (h ^ 0xFF) * 0x100000001B3;
}

// the pad's four keys where its ends are, in the pad's own 32 units
constexpr float kEndSize = 8.2f, kEndEdge = 0.55f;
constexpr Point kEndAt[kEnds] = {{8.9f, 0.6f}, {8.9f, 17.3f}, {0.5f, 8.95f}, {17.3f, 8.95f}};
// where the game puts the 16 by 16 picture of a lit end there
constexpr Point kLitAt[kEnds] = {{7.4f, 0}, {7.4f, 15.4f}, {0, 7.4f}, {15.4f, 7.4f}};

void PadKey(Canvas& c, int end, Point from, bool lit) {
    Point lo{kEndAt[end].x - from.x, kEndAt[end].y - from.y};
    KeyCap(c, g_keys.end[end], lo, {lo.x + kEndSize, lo.y + kEndSize}, kEndEdge, lit);
}

// the page `times` as large, between its texels as the renderer would draw it
std::vector<uint32_t> Enlarged(const std::vector<uint32_t>& from, uint32_t w, uint32_t h, uint32_t times) {
    std::vector<uint32_t> out(size_t(w) * h * times * times);
    auto at = [](uint32_t i, uint32_t times, uint32_t count, uint32_t& next, uint32_t& part) {
        float p = std::max(0.0f, (i + 0.5f) / times - 0.5f);
        uint32_t k = uint32_t(p);
        next = std::min(k + 1, count - 1);
        part = uint32_t((p - k) * 256);
        return k;
    };
    // two channels at a time, eight bits apart
    auto mix = [](uint32_t a, uint32_t b, uint32_t t) {
        constexpr uint32_t kOdd = 0x00FF00FF;
        uint32_t low = ((a & kOdd) * (256 - t) + (b & kOdd) * t) >> 8 & kOdd;
        uint32_t high = ((a >> 8 & kOdd) * (256 - t) + (b >> 8 & kOdd) * t) & ~kOdd;
        return low | high;
    };
    std::vector<uint32_t> row(w);
    for (uint32_t y = 0; y < h * times; y++) {
        uint32_t next, part, k = at(y, times, h, next, part);
        for (uint32_t x = 0; x < w; x++) row[x] = mix(from[size_t(k) * w + x], from[size_t(next) * w + x], part);
        uint32_t* to = &out[size_t(y) * w * times];
        for (uint32_t x = 0; x < w * times; x++) {
            uint32_t i = at(x, times, w, next, part);
            to[x] = mix(row[i], row[next], part);
        }
    }
    return out;
}

constexpr float kCap = 33, kCapEdge = 1.5f;  // a key's side and its outline's width in a button's 64 units

// the painted buttons' middles on a journal's page, the same on each
constexpr int kSelectX = 201, kBackX = 372, kPaintedY = 398;

// the paper from beside a painted button over it, fading into what is around
void PaintOver(std::vector<uint32_t>& page, uint32_t width, int x, int y) {
    constexpr int kHalfWidth = 17, kHalfHeight = 20, kBeside = 32;
    constexpr float kPainted = 0.8f;  // the button's own part of that ellipse
    for (int dy = -kHalfHeight; dy <= kHalfHeight; dy++) {
        for (int dx = -kHalfWidth; dx <= kHalfWidth; dx++) {
            float r = std::hypot(float(dx) / kHalfWidth, float(dy) / kHalfHeight);
            float part = std::clamp((1 - r) / (1 - kPainted), 0.0f, 1.0f);
            uint32_t& to = page[size_t(y + dy) * width + x + dx];
            uint32_t from = page[size_t(y + dy) * width + x + dx - kBeside], out = 0xFF000000;
            for (int shift = 0; shift < 24; shift += 8) {
                float a = float((to >> shift) & 0xFF), b = float((from >> shift) & 0xFF);
                out |= uint32_t(a + (b - a) * part + 0.5f) << shift;
            }
            to = out;
        }
    }
}

void DrawPage(uint32_t& width, uint32_t& height, std::vector<uint32_t>& bgra) {
    constexpr int kKeyWidth = 34, kKeyHeight = 32;  // the page's texels are taller than wide on the screen
    for (bool back : {false, true})
        if (!(back ? g_keys.back : g_keys.select).empty()) PaintOver(bgra, width, back ? kBackX : kSelectX, kPaintedY);
    uint32_t times = Fineness(float(kLines) / 448, 3);
    bgra = Enlarged(bgra, width, height, times);
    width *= times;
    height *= times;
    for (bool back : {false, true}) {
        const std::string& key = back ? g_keys.back : g_keys.select;
        if (key.empty()) continue;
        Canvas c(kKeyWidth * times, kKeyHeight * times, kCap, kCap);
        ButtonPicture(c, key, {0, 0}, {kCap, kCap}, kCapEdge);
        uint32_t left = uint32_t((back ? kBackX : kSelectX) - kKeyWidth / 2), top = uint32_t(kPaintedY - kKeyHeight / 2);
        c.Put(bgra, width, left * times, top * times);
    }
}

}  // namespace

void NoteKeyboard() { g_device = kKeyboard; }
void NoteController() { g_device = kController; }
void NoteControllers(bool any) { g_controllers = any; }

bool KeyText(const char* text, std::string& out) {
    // most of what the game writes names no button
    if (!std::strstr(text, "ress ") && !std::strstr(text, "Use ")) return false;
    if (!KeysShown()) return false;
    std::string_view s = text;
    for (const Word& w : kWords) {
        std::string_view before = w.before, button = w.button;
        size_t at = s.find(std::string(before) + w.button);
        if (at == std::string_view::npos) continue;
        std::string key = w.action ? MainKey(w.action) : ZoomKeys();
        if (key.empty()) return false;
        if (w.action) key = WordOf(key);
        if (button.ends_with(kToContinue)) button.remove_suffix(kToContinue.size());
        at += before.size();
        // LEFT MOUSE where LEFT MOUSE BUTTON makes too long a line
        size_t longer = key.rfind(kMouseButton);
        if (longer != std::string::npos && s.size() - button.size() + key.size() > kLine)
            key.replace(longer, kMouseButton.size(), kMouse);
        out = std::string(s.substr(0, at)) + key + std::string(s.substr(at + button.size()));
        return true;
    }
    return false;
}

uint32_t PromptPictures() {
    Keys now;
    now.shown = KeysShown();
    if (now.shown) {
        now.height = int(app::RenderScale(kLines) * kLines + 0.5f);
        for (size_t i = 0; i < std::size(kGlyphs); i++)
            if (kGlyphs[i].action) now.button[i] = MainKey(kGlyphs[i].action);
        for (int i = 0; i < kEnds; i++) now.end[i] = MainKey(kEndActions[i]);
        now.select = MainKey("action");
        now.back = MainKey("pause");
    }
    if (now != g_keys) {
        g_keys = std::move(now);
        g_version++;
    }
    return g_version;
}

uint64_t PromptPicture(uint64_t key, uint32_t width, uint32_t height) {
    if (!g_keys.shown) return 0;
    const Glyph* glyph = nullptr;
    uint64_t name = Mixed(key, std::to_string(g_keys.height));
    if (width == kPageWidth && height == kPageHeight) {
        if (!std::binary_search(std::begin(kPages), std::end(kPages), key)) return 0;
        glyph = &kPage;
        name = Mixed(Mixed(name, g_keys.select), g_keys.back);
    } else {
        for (size_t i = 0; i < std::size(kGlyphs) && !glyph; i++) {
            if (kGlyphs[i].texture != key) continue;
            glyph = &kGlyphs[i];
            // a button with no key keeps the game's picture
            if (glyph->kind == Kind::Button && g_keys.button[i].empty()) return 0;
            if (glyph->kind == Kind::Button) name = Mixed(name, g_keys.button[i]);
            else for (const std::string& end : g_keys.end) name = Mixed(name, end);
        }
        if (!glyph) return 0;
    }
    g_named[name] = glyph;
    return name;
}

bool DrawPrompt(uint64_t name, uint32_t& width, uint32_t& height, std::vector<uint32_t>& bgra) {
    auto it = g_named.find(name);
    if (it == g_named.end()) return false;
    const Glyph& glyph = *it->second;
    if (glyph.kind == Kind::Page) {
        DrawPage(width, height, bgra);
        return true;
    }
    bool button = glyph.kind == Kind::Button;
    // a button's unit is 0.62 of a line, the pad's just under one
    uint32_t times = button ? Fineness(0.62f, 8) : Fineness(0.95f, 12);
    float units_x = float(width), units_y = float(height);
    width *= times;
    height *= times;
    Canvas c(width, height, units_x, units_y);
    if (button) {
        constexpr Point kAt{4.5f, 3.5f};
        ButtonPicture(c, g_keys.button[&glyph - kGlyphs], kAt, {kAt.x + kCap, kAt.y + kCap}, kCapEdge);
    } else if (glyph.kind == Kind::PadEnd) {
        PadKey(c, glyph.lit, kLitAt[glyph.lit], true);
    } else {
        for (int end = 0; end < kEnds; end++) PadKey(c, end, {0, 0}, end == glyph.lit);
    }
    bgra.assign(size_t(width) * height, 0);
    c.Put(bgra, width, 0, 0);
    return true;
}

}  // namespace game
