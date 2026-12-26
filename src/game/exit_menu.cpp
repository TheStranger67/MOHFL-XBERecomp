// EXIT GAME?: on the main menu Escape, or B on a controller, does nothing in the game but keep its film away. Here it asks
// whether to leave, as the pause screen asks before it aborts a mission: the same plate with YES and NO, NO the selected
// one, its letters, colours and pulse. The main menu's file goes back with that question added to its elements, hidden,
// and without a script: while it is up all keys are this file's.
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string_view>
#include <vector>

#include "common/menu.h"
#include "game/exit_menu.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

using kernel::R32;
using kernel::W32;
using namespace screens;
using namespace screen_file;

constexpr uint32_t kMainScreen = 0;
// the file on the disc
constexpr uint32_t kLength = 0x7523, kElements = 0x30, kCount = exit_menu::kQuestion;
constexpr uint64_t kHash = 0x5394F3C154989D89;
constexpr uint32_t kOwnQuestion = 128;      // in the first element's state: the game asks something itself
constexpr uint32_t kOwnCaptions[] = {0x2754, 0x2A94, 0x29D0};  // states of the elements with its BROWSE and SELECT
// Pictures are drawn by an order each has from its name, whatever the elements': this black square, made to be put under
// a question, is over all of the desk, and the buttons are over it. Texts come last.
constexpr uint32_t kBlackSquare = 23, kBlackSquareSet = 4;

// the pause screen's, in the menus' 640 by 448
constexpr float kWidth = 640, kHeight = 448, kPlateX = 170, kPlateY = 124, kPlateWidth = 300, kPlateHeight = 200;
constexpr uint8_t kShadeAlpha = 90, kPlateAlpha = 128;  // its plate's is 100: here there is bright paper under it
constexpr uint16_t kFont = 1, kCaptionFont = 8;  // of set 9
struct Colour {
    float r, g, b;
};
constexpr Colour kChosen{230, 60, 60}, kInk{100, 100, 100}, kCaptionInk{127, 127, 127};

// what is where in the file
struct Text {
    uint32_t state = 0, item = 0;
};
struct Made {
    uint32_t state = 0, ends[2] = {};  // of the question, of the direction pad's lit left and right
    Text choice[2];
};
Made made;

using Clock = std::chrono::steady_clock;
struct {
    uint32_t data = 0;  // the main menu's, 0 while it is not up
    bool open = false;
    Clock::time_point opened{}, selected{}, stick{};  // since when it is, the choice is, when a held stick steps again
} g;

uint32_t AddText(File& f, std::string_view text, float x, float y, uint16_t font, uint32_t align, Colour c) {
    std::vector<char> chars(text.begin(), text.end());
    chars.push_back(0);
    uint32_t at = f.Add(chars), string = f.Add(String{1, uint32_t(text.size()), at});
    f.Point(string + uint32_t(offsetof(String, chars)));  // it is not in the file's list of them
    uint32_t item = f.Add(TextItem{.font = font, .align = align, .colour = {c.r, c.g, c.b, 254}, .x = x, .y = y});
    f.Set(item, int32_t(string) - int32_t(item));
    return item;
}

// a darker part of the screen
Picture Shade(float x, float y, float w, float h, uint8_t alpha) {
    Picture p = PictureAt(kBlackSquare, kBlackSquareSet, kLoaded | kBlended, 1, 1, {0, 0, 1, 1}, x, y, w, h);
    for (Corner& c : p.corners) c.colour[3] = alpha;
    return p;
}

bool IsMain(uint32_t player) {
    uint32_t entry = CurrentOf(player);
    if (!entry || player == R32(kPauseHolder) || R16(entry) || R16(entry + 2) != kMainScreen) return false;
    uint32_t data = R32(entry + 8);
    return data && R32(data) > kCount;  // the file with the question
}

uint32_t Choice() { return R32(g.data + made.state + exit_menu::kChoice); }

void Select(uint32_t choice) {
    W32(g.data + made.state + exit_menu::kChoice, choice);
    g.selected = Clock::now();
}

void Show() {
    for (uint32_t at : {0u, kActive}) W32(g.data + made.state + at, g.open);
    for (uint32_t state : kOwnCaptions) W32(g.data + state, !g.open);
    if (!g.open) return;
    // the chosen one fades and comes back
    constexpr float kDown = 450, kUp = 600, kLeast = 0.4f;
    float t = std::fmod(std::chrono::duration<float, std::milli>(Clock::now() - g.selected).count(), kDown + kUp);
    float pulse = t < kDown ? 1 - (1 - kLeast) * t / kDown : kLeast + (1 - kLeast) * (t - kDown) / kUp;
    for (uint32_t i = 0; i < std::size(made.choice); i++) {
        const Text& text = made.choice[i];
        bool chosen = i == Choice();
        const Colour& c = chosen ? kChosen : kInk;
        const float colour[] = {c.r, c.g, c.b};
        for (uint32_t k = 0; k < 3; k++) WF32(g.data + text.item + uint32_t(offsetof(TextItem, colour)) + 4 * k, colour[k]);
        WF32(g.data + text.state + kAlpha, chosen ? pulse : 1);
    }
    // one end lights up as the other goes out
    constexpr float kTurn = 600;
    float wave = std::abs(std::fmod(std::chrono::duration<float, std::milli>(Clock::now() - g.opened).count(), 2 * kTurn) / kTurn - 1);
    WF32(g.data + made.ends[0] + kAlpha, wave);
    WF32(g.data + made.ends[1] + kAlpha, 1 - wave);
}

void Play(X86Context& ctx, Sound sound) { Command(ctx, kPlaySound, 1, sound); }

}  // namespace

namespace exit_menu {

File WithQuestion(const void* data) {
    if (Hash(static_cast<const uint8_t*>(data), kLength) != kHash) return {};
    File f(data, kLength);
    auto elements = f.List<Element>(kElements, kCount);
    enum { kChange = kNo + 1, kPad, kLeftEnd, kRightEnd, kChoose };

    auto picture = [&](const Picture& p) { return Entry{kPicture, 0, f.Add(p)}; };
    auto text = [&](uint32_t item) { return Entry{kText, 0, item}; };
    auto child = [](int element) { return Entry{kChild, kChild, uint32_t(element)}; };
    // numbered in the order they are added
    auto element = [&](float x, float y, const std::vector<Entry>& entries, bool shows = true) {
        State state;
        state.visible = shows;
        state.x = x, state.y = y;
        uint32_t at = f.Add(state);
        f.Add(uint32_t(1));  // kChoice, NO
        uint32_t flag = f.Add(uint32_t(1)), layer = AddLayer(f, flag, entries);
        std::vector<Event> events;
        for (const Entry& e : entries)
            if (e.type == kChild) events.push_back({kChilds, kChild, e.at});
        elements.push_back({at, 1, f.Add(layer), uint32_t(events.size()), f.Add(events)});
        return at;
    };
    constexpr uint32_t kCentred = 0x10;
    constexpr float kSide = 32, kButton = 20, kPadCut = 26;
    auto button = [&](uint32_t number, float side, float w, float h, float x, float y, float shown_w, float shown_h) {
        return picture(PictureAt(number, kButtons, kLoaded | kBlended, side, side, {0, 0, w, h}, x, y, shown_w, shown_h));
    };

    uint32_t title = AddText(f, "Exit game?", 150, 60, kFont, kCentred, kInk);
    made.state = element(kPlateX, kPlateY,
                         {picture(Shade(-kPlateX, -kPlateY, kWidth, kHeight, kShadeAlpha)),
                          picture(Shade(0, 0, kPlateWidth, kPlateHeight, kPlateAlpha)), text(title), child(kYes), child(kNo),
                          child(kChange), child(kChoose)},
                         false);
    made.choice[0].item = AddText(f, "YES", 1, 2, kFont, 0, kInk);
    made.choice[0].state = element(58, 118, {text(made.choice[0].item)});
    made.choice[1].item = AddText(f, "NO", 1, 2, kFont, 0, kInk);
    made.choice[1].state = element(200, 117, {text(made.choice[1].item)});
    element(24, 156, {child(kPad), text(AddText(f, "CHANGE", 30, 4, kCaptionFont, 0, kCaptionInk))});
    element(0, 0, {button(6, kSide, kPadCut, kPadCut, 0, 0, kPadCut, kPadCut), child(kLeftEnd), child(kRightEnd)});
    made.ends[0] = element(0, 8, {button(10, kSide / 2, 10, 11, 0, 0, 10, 11)});
    made.ends[1] = element(16, 8, {button(8, kSide / 2, 10, 11, 0, 0, 10, 11)});
    element(174, 156, {button(4, kSide, kButton, kButton, 0, 0, 24, 24),
                       text(AddText(f, "CHOOSE", 30, 4, kCaptionFont, 0, kCaptionInk))});

    Adopt(f, elements[0], kQuestion, f.Add(uint32_t(1)));
    uint32_t table = f.Add(elements);
    f.Set(0, uint32_t(elements.size()));
    f.Set(4, table);
    return f;
}

void Frame(X86Context& ctx, uint32_t holder) {
    if (holder == kPauseHolder) return;
    uint32_t player = R32(holder);
    uint32_t data = IsMain(player) ? R32(CurrentOf(player) + 8) : 0;
    if (data != g.data) g.open = false;
    g.data = data;
    if (!data) return;
    Show();
    if (g.open) Command(ctx, kStayAwake, 0, 0);
}

bool Press(X86Context& ctx, uint32_t player, uint32_t key, float value) {
    constexpr uint32_t kStart = 0;
    if (!g.data || !IsMain(player) || R32(CurrentOf(player) + 8) != g.data) return false;
    if (!g.open) {
        uint32_t root = R32(R32(g.data + 4));
        if (key != kBackKey || !R32(root) || !R32(root + kActive) || R32(root + kOwnQuestion)) return false;
        g.open = true;
        g.opened = Clock::now();
        Select(1);
        Play(ctx, kChooseSound);
        return true;
    }
    auto step = [&](uint32_t choice) {
        if (choice == Choice()) return;
        Select(choice);
        Play(ctx, kMoveSound);
    };
    auto close = [&](Sound sound) {
        g.open = false;
        Play(ctx, sound);
    };
    switch (key) {
        case kLeft: step(0); break;
        case kRight: step(1); break;
        case kStickX: {
            constexpr float kFar = 30;
            constexpr auto kAgain = std::chrono::milliseconds(500);
            if (std::abs(value) <= kFar || Clock::now() < g.stick) break;
            g.stick = Clock::now() + kAgain;
            step(value > 0);
            break;
        }
        case kStart:
        case kSelect:
            if (Choice()) {
                close(kBackSound);
            } else {
                Play(ctx, kChooseSound);
                app::CloseGame();
            }
            break;
        case kBackKey: close(kBackSound); break;
        default: break;
    }
    return true;
}

}  // namespace exit_menu
