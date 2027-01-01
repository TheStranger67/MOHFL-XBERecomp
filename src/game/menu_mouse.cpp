// The mouse in the game's own menus: what lies under the arrow becomes the selected item, the left button chooses it,
// the right one goes back, the wheel steps, and the captions beside the button pictures can be clicked.
//
// The menus are screens of a UI library, each a tree of elements with pictures and texts, and a script that answers
// keys: the D-pad's step a variable of an element, the selected item. The game has no notion of pointing at one, so a
// table says for every screen which variable that is, which keys step it and where its items are; the mouse gives the
// script those keys until the variable is the item's, in one frame (a list that moves its rows takes a few) and with one
// sound. So the game does everything itself, as with a controller, and an item it skips (a locked one) stays out of
// reach.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "common/aspect.h"
#include "common/controllers.h"
#include "common/keyboard_mouse.h"
#include "common/menu_cursor.h"
#include "game/exit_menu.h"
#include "game/multiplayer.h"
#include "game/recomp_menu.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

using kernel::R32;
using namespace screens;

constexpr uint32_t kPauseController = 0x1479DC;     // the one that paused, -1 for none

// ---- where the items are

// in the screens' own 640x448
struct Box {
    float x0, y0, x1, y1;
    bool Has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    float Size() const { return (x1 - x0) * (y1 - y0); }
};

enum class Is : uint8_t {
    Pictures,  // all the pictures of `element`
    Text,      // text `text` of `element`
    Row,       // `box`, while a text of the group that shows starts in it
    Area,      // `box`
    Askew,     // `corners`, clockwise, over whatever else is there
};
constexpr int kAny = -1;  // whichever is selected
struct Point {
    float x, y;
};
struct Item {
    int value;
    Is is;
    int element = 0;
    int text = 0;
    Box box = {};
    Key key = kSelect;  // what a click on it gives
    int also = kAny;    // a second value of the same item
    std::span<const Point> corners = {};
};
constexpr Item Pictures(int value, int element, int also = kAny) {
    return {.value = value, .is = Is::Pictures, .element = element, .also = also};
}
constexpr Item Text(int value, int element, int text = 0) {
    return {.value = value, .is = Is::Text, .element = element, .text = text};
}
constexpr Item Row(int value, float x0, float y0, float x1, float y1, Key key = kSelect) {
    return {.value = value, .is = Is::Row, .box = {x0, y0, x1, y1}, .key = key};
}
constexpr Item Area(int value, float x0, float y0, float x1, float y1, Key key = kSelect) {
    return {.value = value, .is = Is::Area, .box = {x0, y0, x1, y1}, .key = key};
}
constexpr Item Askew(int value, std::span<const Point> corners) {
    return {.value = value, .is = Is::Askew, .corners = corners};
}

struct Variable {
    int element = -1;
    uint32_t at = 0;  // in its state
};
// what has to hold before the group's variable counts: a panel of the screen, a page of it. Keys make it hold.
struct Gate {
    Variable variable;
    int value = 0;
    Key previous = kNoKey, next = kNoKey;
};
// a list longer than its rows: the selected entry's row on the screen, and how many entries there are
struct Scroll {
    uint32_t row = 0, count = 0;
    int rows = 0;
};
struct Group {
    int screen;
    int active;  // the element that takes the keys, the group is there while it does
    Variable variable;
    Key previous, next;
    std::span<const Item> items;
    Gate gate = {};
    std::span<const int> rows = {};  // a grid's: the first value of each, with up and down between them
    Scroll scroll = {};
};

// The main menu's desk: headphones, tin soldiers, folder, pistol, box, film cans. The pictures of most of them show only
// while they are the selected one, and else the desk's own picture has them.
constexpr Point kFolder[] = {{245, 142}, {403, 193}, {252, 411}, {58, 316}};
constexpr Item kMain[] = {
    Area(0, 0, 147, 144, 291),
    Area(1, 0, 40, 204, 206),
    Askew(2, kFolder),
    Pictures(3, 14),  // there once a mission is to be gone on with
    Area(4, 364, 0, 620, 152),
    Area(5, 512, 136, 640, 307),
    // the sign with the item's name between two arrows
    Area(kAny, 150, 47, 249, 113, kLeft), Area(kAny, 249, 47, 347, 113, kRight),
};
constexpr Item kMainQuestion[] = {Text(0, 35), Text(1, 36)};
constexpr Item kExitQuestion[] = {Text(0, exit_menu::kYes), Text(1, exit_menu::kNo)};
constexpr Item kOptions[] = {
    Area(0, 4, 169, 164, 385),   Area(1, 81, 321, 145, 369),  Area(2, 160, 268, 304, 348),
    Area(3, 280, 214, 456, 286), Area(4, 372, 337, 548, 417), Area(5, 428, 271, 580, 359),
    Area(recomp_menu::kOptionsItem, 288, 0, 368, 87),
};
constexpr Item kGalleryBox[] = {Area(kAny, 66, 189, 277, 373)};
constexpr Point kExtras[] = {{386, 289}, {414, 275}, {576, 395}, {549, 422}};
constexpr Item kGalleryMission[] = {
    Area(0, 258, 295, 450, 378), Area(1, 281, 378, 520, 430), Askew(2, kExtras),
    Area(kAny, 66, 189, 252, 373, kBackKey),  // to another mission
};
constexpr Item kRecords[] = {Area(0, 232, 55, 480, 216), Area(1, 152, 216, 472, 370)};
constexpr Item kMedals[] = {
    Pictures(0, 1), Pictures(1, 2), Pictures(2, 9, 7), Pictures(3, 3), Pictures(4, 4),
    Pictures(5, 5), Pictures(6, 6), Pictures(8, 7),    Pictures(9, 8),
};
constexpr int kMedalRows[] = {0, 5};

// the two typing screens' cipher machine
constexpr Item KeyAt(int value, float x, float y) { return Area(value, x, y, x + 40, y + 40); }
constexpr Item kLetters[] = {
    KeyAt(0, 86, 257),   KeyAt(1, 140, 257),  KeyAt(2, 191, 257),  KeyAt(3, 242, 257),  KeyAt(4, 295, 257),
    KeyAt(5, 349, 257),  KeyAt(6, 406, 257),  KeyAt(7, 460, 257),  KeyAt(8, 516, 257),  KeyAt(9, 96, 332),
    KeyAt(10, 146, 332), KeyAt(11, 195, 332), KeyAt(12, 246, 332), KeyAt(13, 297, 332), KeyAt(14, 346, 332),
    KeyAt(15, 404, 332), KeyAt(16, 457, 332), KeyAt(17, 511, 332), KeyAt(18, 76, 396),  KeyAt(19, 129, 398),
    KeyAt(20, 179, 398), KeyAt(21, 228, 398), KeyAt(22, 276, 398), KeyAt(23, 327, 398), KeyAt(24, 377, 398),
    KeyAt(25, 427, 398), KeyAt(26, 485, 398), KeyAt(27, 533, 396),
};
constexpr int kLetterRows[] = {0, 9, 18};

constexpr Item kAudio[] = {Area(0, 95, 68, 230, 190), Area(1, 420, 68, 552, 190)};
constexpr Item CodeAt(int i) { return Row(i, 80, 92 + 31.0f * float(i), 540, 123 + 31.0f * float(i)); }
constexpr Item kCodes[] = {CodeAt(0), CodeAt(1), CodeAt(2), CodeAt(3), CodeAt(4),
                           CodeAt(5), CodeAt(6), CodeAt(7), CodeAt(8), CodeAt(9)};
constexpr Item kDifficulty[] = {Area(1, 110, 56, 530, 156), Area(2, 110, 166, 530, 266), Area(3, 110, 276, 530, 376)};
constexpr Item kController[] = {
    Area(0, 61, 134, 301, 400),  Area(1, 329, 137, 457, 236), Area(2, 467, 137, 595, 236),
    Area(3, 398, 239, 526, 338), Area(4, 383, 343, 543, 383),
};
constexpr Item kLayoutPicture[] = {Area(kAny, 60, 70, 580, 380)};
constexpr Item kNewGameLayout[] = {Area(0, 20, 79, 322, 335), Area(1, 322, 80, 624, 336)};
constexpr Item kSwitch[] = {Area(kAny, 160, 14, 474, 396)};

// after a mission
constexpr Item kAfter[] = {Row(0, 200, 164, 560, 204), Row(1, 200, 204, 560, 244), Row(2, 200, 244, 560, 284),
                           Row(3, 200, 284, 560, 324)};
constexpr Item kAfterQuestion[] = {Row(0, 200, 232, 560, 274), Row(1, 200, 274, 560, 316)};
constexpr Item kAfterWarning[] = {Text(0, 25), Text(1, 26)};

// the mission log: the missions, one opened with its levels, and the card with the saved games
constexpr float kLogLeft = 60, kLogRight = 430, kLogLine = 40;
constexpr Item MissionAt(int i) {
    return Row(i, kLogLeft, 95 + kLogLine * float(i), kLogRight, 95 + kLogLine * float(i + 1));
}
constexpr Item kMissions[] = {MissionAt(0), MissionAt(1), MissionAt(2), MissionAt(3),
                              MissionAt(4), MissionAt(5), MissionAt(6)};
constexpr Item LevelAt(int i, int first = 0) {
    return Row(first + i, kLogLeft, 135 + kLogLine * float(i), kLogRight, 135 + kLogLine * float(i + 1));
}
constexpr Item kCloses = Row(kAny, kLogLeft, 95, kLogRight, 135, kBackKey);  // the mission's name
constexpr Item kLevels[] = {
    LevelAt(0), LevelAt(1), LevelAt(2), LevelAt(3), LevelAt(4), LevelAt(5), kCloses,
};
// 0 is the briefing, which D-Day has none of
constexpr Item kDDayLevels[] = {LevelAt(0, 1), LevelAt(1, 1), kCloses};
constexpr Item CardAt(int i) { return Row(i, 370, 326 + 20.0f * float(i), 540, 346 + 20.0f * float(i)); }
constexpr Item kCard[] = {CardAt(0), CardAt(1), CardAt(2), CardAt(3)};
constexpr Item kCardQuestion[] = {Text(0, 227), Text(1, 228)};
constexpr Gate kMissionPanel = {{0, 116}, 0, kLeft, kRight}, kCardPanel = {{0, 116}, 1, kLeft, kRight};

// the saved games' three screens
constexpr Item kStorage[] = {Row(kAny, 120, 182, 590, 208)};
constexpr Item SaveAt(int i) { return Row(i, 120, 206 + 23.0f * float(i), 560, 229 + 23.0f * float(i)); }
constexpr Item kSaves[] = {SaveAt(0), SaveAt(1), SaveAt(2), SaveAt(3), SaveAt(4), SaveAt(5), SaveAt(6)};
constexpr int kSaveRows = int(std::size(kSaves));
constexpr Item YesNo(int value, int element) { return Text(value, element, 7 + value); }
constexpr Item kLoadQuestion[] = {YesNo(0, 3), YesNo(1, 3)}, kSaveQuestion[] = {YesNo(0, 18), YesNo(1, 18)},
               kLeaveQuestion[] = {YesNo(0, 19), YesNo(1, 19)}, kDeleteQuestion[] = {YesNo(0, 15), YesNo(1, 15)};

constexpr Item kPause[] = {Text(0, 2), Text(1, 3)};
constexpr Item kPauseQuestion[] = {Text(0, 7), Text(1, 6)};

enum Screen {
    kMainMenu = 0, kOptionsMenu, kGallery, kRecordsMenu, kStats, kMedalBox, kSaveName, kPassword, kAudioMenu, kBonus,
    kDifficultyMenu, kControllerMenu, kLayouts, kCustomLayout, kEvaluation, kAfterMission, kLoad, kSave,
    kRecompSheet = int(recomp_menu::kScreen),
    kFirstJournal = 18, kLastJournal = 36,  // with the reward's film, 35, which has nothing to point at
    kSubtitles = 37, kMissionLog, kNewLayout, kMultiplayer, kDelete = 43,
    kIntro = 100, kPauseScreen,  // of the pause's own set, the first of them only before D-Day
};

// of a screen's groups the first that is there counts, so what covers another comes before it
constexpr Group kGroups[] = {
    {kMainMenu, exit_menu::kQuestion, {exit_menu::kQuestion, exit_menu::kChoice}, kLeft, kRight, kExitQuestion},
    {kMainMenu, 29, {29, 112}, kLeft, kRight, kMainQuestion},
    {kMainMenu, 0, {0, 116}, kLeft, kRight, kMain},
    {kOptionsMenu, 0, {0, 116}, kLeft, kRight, kOptions},
    {kGallery, 29, {29, 112}, kLeft, kRight, kGalleryBox},
    {kGallery, 18, {18, 112}, kLeft, kRight, kGalleryMission},
    {kGallery, 3, {3, 112}, kLeft, kRight, kGalleryBox},
    {kRecordsMenu, 0, {0, 120}, kUp, kDown, kRecords},
    {kMedalBox, 0, {0, 120}, kLeft, kRight, kMedals, {}, kMedalRows},
    {kSaveName, 0, {0, 128}, kLeft, kRight, kLetters, {}, kLetterRows},
    {kPassword, 0, {0, 124}, kLeft, kRight, kLetters, {}, kLetterRows},
    {kAudioMenu, 0, {0, 120}, kLeft, kRight, kAudio},
    {kBonus, 0, {0, 216}, kUp, kDown, kCodes},
    {kDifficultyMenu, 0, {0, 112}, kUp, kDown, kDifficulty},
    {kControllerMenu, 0, {0, 120}, kLeft, kRight, kController},
    {kLayouts, 0, {0, 120}, kLeft, kRight, kLayoutPicture},
    {kAfterMission, 19, {19, 112}, kLeft, kRight, kAfterWarning},
    {kAfterMission, 0, {0, 124}, kUp, kDown, kAfter, {{0, 140}, 0}},
    {kAfterMission, 0, {0, 148}, kUp, kDown, kAfterQuestion},
    {kLoad, 3, {3, 148}, kUp, kDown, kLoadQuestion},
    {kLoad, 4, {4, 1176}, kUp, kDown, kSaves, {}, {}, {1204, 1192, kSaveRows}},
    {kLoad, 1, {1, 140}, kUp, kDown, kStorage},
    {kSave, 18, {18, 144}, kUp, kDown, kSaveQuestion},
    {kSave, 19, {19, 132}, kUp, kDown, kLeaveQuestion},
    {kSave, 3, {3, 148}, kUp, kDown, kLoadQuestion},
    {kSave, 5, {5, 1180}, kUp, kDown, kSaves, {}, {}, {1208, 1196, kSaveRows}},
    {kSave, 2, {2, 140}, kUp, kDown, kStorage},
    {kDelete, 15, {15, 144}, kUp, kDown, kDeleteQuestion},
    {kDelete, 3, {3, 1176}, kUp, kDown, kSaves, {}, {}, {1204, 1192, kSaveRows}},
    {kDelete, 1, {1, 140}, kUp, kDown, kStorage},
    {kSubtitles, 0, {}, kNoKey, kNoKey, kSwitch},
    {kNewLayout, 0, {0, 116}, kLeft, kRight, kNewGameLayout, {{0, 124}, 1}},
    {kNewLayout, 0, {}, kNoKey, kNoKey, kLayoutPicture, {{0, 124}, 0}},
    {kPauseScreen, 5, {5, 112}, kLeft, kRight, kPauseQuestion},
    {kPauseScreen, 1, {1, 116}, kLeft, kRight, kPause},
};
// the mission log has two panels, both there to point at: a click or the arrow on one makes it the one with the keys
constexpr Group kLog[] = {
    {kMissionLog, 3, {3, 160}, kUp, kDown, kDDayLevels, kMissionPanel},
    {kMissionLog, 32, {32, 160}, kUp, kDown, kLevels, kMissionPanel},
    {kMissionLog, 61, {61, 160}, kUp, kDown, kLevels, kMissionPanel},
    {kMissionLog, 90, {90, 160}, kUp, kDown, kLevels, kMissionPanel},
    {kMissionLog, 119, {119, 160}, kUp, kDown, kLevels, kMissionPanel},
    {kMissionLog, 148, {148, 160}, kUp, kDown, kLevels, kMissionPanel},
    {kMissionLog, 187, {187, 160}, kUp, kDown, kLevels, kMissionPanel},
    {kMissionLog, 2, {2, 120}, kUp, kDown, kMissions, kMissionPanel},
};
constexpr Group kLogCard = {kMissionLog, 217, {217, 116}, kUp, kDown, kCard, kCardPanel};
constexpr Group kLogQuestion = {kMissionLog, 222, {222, 112}, kLeft, kRight, kCardQuestion};

// ---- a screen as it is now

// a picture or a text that shows
struct Shown {
    bool text;
    int element;
    int index;     // among the element's texts or pictures, those that do not show too
    Box box;
    uint32_t picture;  // its number, and in the upper half its set's
};
constexpr float kLeastAlpha = 0.05f;
constexpr float kLetter = 12, kLine = 26;  // about a letter's width and a line's height

struct View {
    uint32_t player = 0, data = 0, elements = 0, count = 0;
    int screen = -1;
    std::vector<Shown> shown;
    std::vector<int> parents;  // of the elements that show

    uint32_t State(int element) const { return R32(elements + kElementSize * uint32_t(element)); }
    bool Takes(int element) const {
        return element >= 0 && uint32_t(element) < count && R32(State(element)) && R32(State(element) + kActive);
    }
    int Value(Variable v) const { return v.element < 0 ? kAny : int(R32(State(v.element) + v.at)); }

    bool Within(int element, int ancestor) const {
        while (element >= 0 && element != ancestor) element = parents[size_t(element)];
        return element == ancestor;
    }

    void Walk(int parent, uint32_t element, float x, float y, float scale, float alpha, int depth) {
        constexpr int kDeepest = 12;
        if (element >= count || depth > kDeepest) return;
        uint32_t e = elements + kElementSize * element, state = R32(e);
        parents[element] = parent;
        alpha *= F32(state + kAlpha);
        if (!R32(state) || alpha < kLeastAlpha) return;
        x += F32(state + kPlace);
        y += F32(state + kPlace + 4);
        scale *= F32(state + kScale);
        int texts = 0, pictures = 0;
        uint32_t layers = R32(e + 8);
        for (uint32_t l = 0; l < R32(e + 4); l++) {
            uint32_t layer = R32(layers + 4 * l), entries = R32(layer + 8);
            bool shows = R32(R32(layer)) != 0;
            for (uint32_t i = 0; i < R32(layer + 4); i++) {
                uint32_t type = R16(entries + 8 * i), item = R32(entries + 8 * i + 4);
                constexpr uint32_t kPicture = 0, kText = 7, kElement = 0xFFFF;
                if (type == kElement) {
                    if (shows) Walk(int(element), item & 0xFFFF, x, y, scale, alpha, depth + 1);
                } else if (type == kPicture) {
                    if (shows) Picture(int(element), pictures, item, x, y);
                    pictures++;
                } else if (type == kText) {
                    if (shows) TextLine(int(element), texts, item, x, y, scale);
                    texts++;
                }
            }
        }
    }
    void Picture(int element, int index, uint32_t item, float x, float y) {
        constexpr uint32_t kCorners = 0x10, kCornerSize = 24, kColour = 0x0C;
        if (!R8(item + kCorners + kColour + 3)) return;
        Box b = {INFINITY, INFINITY, -INFINITY, -INFINITY};
        for (uint32_t c = 0; c < 4; c++) {
            float cx = x + F32(item + kCorners + kCornerSize * c), cy = y + F32(item + kCorners + kCornerSize * c + 4);
            b = {std::min(b.x0, cx), std::min(b.y0, cy), std::max(b.x1, cx), std::max(b.y1, cy)};
        }
        shown.push_back({false, element, index, b, R32(item)});
    }
    void TextLine(int element, int index, uint32_t item, float x, float y, float scale) {
        constexpr uint32_t kAlign = 0x10, kOwnAlpha = 0x20, kTextPlace = 0x34, kCentred = 0x10, kToRight = 0x20;
        uint32_t string = R32(item);
        if (!string || !R32(string + 8) || F32(item + kOwnAlpha) < kLeastAlpha) return;
        std::string_view s = static_cast<const char*>(kernel::HostPtr(R32(string + 8)));
        constexpr std::string_view kUnset = "~_DoNotTranslate";
        if (s.find_first_not_of(' ') == s.npos || s.starts_with(kUnset)) return;
        float width = std::max(float(s.size()), 2.0f) * kLetter * scale;
        x += F32(item + kTextPlace);
        y += F32(item + kTextPlace + 4);
        uint32_t align = R32(item + kAlign);
        if (align == kCentred) x -= width / 2;
        else if (align == kToRight) x -= width;
        shown.push_back({true, element, index, {x, y, x + width, y + kLine * scale}, 0});
    }

    // the screen that is up; false for none, or while one gives way to another
    bool Open(uint32_t holder) {
        player = R32(holder);
        if (!player || !R32(player + kPlayerCount)) {
            player = 0;
            return false;
        }
        uint32_t current = R32(player + kPlayerCurrent);
        if ((R32(player + kPlayerFlags) & kBusy) || current >= R32(player + kPlayerCount)) return false;
        uint32_t entry = R32(player + kPlayerScreens) + kScreenSize * current;
        data = R32(entry + 8);
        if (!data) return false;
        screen = int(R16(entry + 2)) + (holder == kPauseHolder ? int(kIntro) : 0);
        count = R32(data);
        elements = R32(data + 4);
        return count && elements;
    }
    void Look() {
        shown.clear();
        parents.assign(count, -1);
        Walk(-1, 0, 0, 0, 1, 1, 0);
    }

    bool Find(const Item& item, int group, Box& box) const {
        constexpr float kPad = 6;
        box = item.box;
        bool found = item.is == Is::Area;
        for (const Shown& s : shown) {
            if (item.is == Is::Row && s.text) {
                found |= box.Has(s.box.x0, s.box.y0) && Within(s.element, group);
            } else if (item.is == Is::Text && s.text && s.element == item.element && s.index == item.text) {
                box = {s.box.x0 - kPad, s.box.y0 - kPad, s.box.x1 + kPad, s.box.y1 + kPad};
                return true;
            } else if (item.is == Is::Pictures && !s.text && s.element == item.element) {
                box = found ? Box{std::min(box.x0, s.box.x0), std::min(box.y0, s.box.y0), std::max(box.x1, s.box.x1),
                                  std::max(box.y1, s.box.y1)}
                            : s.box;
                found = true;
            }
        }
        return found;
    }
};

// ---- giving the script its keys

bool g_muted = false;      // the stepping's sounds are kept back
int g_sound = -1;          // the last of them

void Send(X86Context& ctx, const View& v, Key key) {
    int controller = v.screen == kPauseScreen ? int(R32(kPauseController)) : 0;
    ctx.esp -= 16;
    uint32_t one = ctx.esp;
    float pressed = 1;
    std::memcpy(kernel::HostPtr(one), &pressed, sizeof(pressed));
    kernel::CallGuest(ctx, kSendKey, {v.player, uint32_t(std::max(controller, 0) + 1), key, 1, one, 0});
    ctx.esp += 16;
}

int RowOf(std::span<const int> rows, int value) {
    int row = -1;
    for (int first : rows) row += value >= first;
    return row;
}

enum class Step {
    There,
    Busy,     // the element moves something and takes no keys until it is done: on with it then
    Unmoved,  // no key did anything
    Stuck,    // it does not get there, and is back where it was
};

// keys until the variable has one of the values
Step StepTo(X86Context& ctx, const View& v, Variable variable, Key previous, Key next, std::span<const int> rows,
            int value, int also) {
    constexpr int kMost = 40;
    int start = v.Value(variable), now = start;
    auto there = [&] { return now == value || (also != kAny && now == also); };
    auto busy = [&] { return !v.Takes(variable.element); };
    auto press = [&](Key key) {
        int was = now;
        Send(ctx, v, key);
        now = v.Value(variable);
        return now != was;
    };
    if (there()) return Step::There;
    if (busy()) return Step::Busy;
    if (previous == kNoKey) return Step::Unmoved;
    bool moved = false;
    for (int i = 0; i < int(rows.size()) && RowOf(rows, now) != RowOf(rows, value); i++)
        moved |= press(RowOf(rows, now) < RowOf(rows, value) ? kDown : kUp);
    // towards it, then the other way: not every list goes round, and one that does may leave items out
    Key ways[] = {now < value ? next : previous, now < value ? previous : next};
    for (Key way : ways) {
        int from = now;
        for (int i = 0; i < kMost && !there(); i++) {
            bool pressed = press(way);
            moved |= pressed;
            if (!there() && busy()) return Step::Busy;
            if (!pressed || now == from) break;
        }
        if (there()) return Step::There;
    }
    if (!moved) return Step::Unmoved;
    for (Key way : ways)
        for (int i = 0; i < kMost && now != start; i++)
            if (!press(way)) break;
    return Step::Stuck;
}

// ---- the frame

struct Hit {
    const Group* group = nullptr;
    const Item* item = nullptr;
    int value = kAny;
    bool operator==(const Hit&) const = default;
};

int ValueOf(const View& v, const Group& g, const Item& item) {
    if (item.value == kAny || !g.scroll.rows) return item.value;
    uint32_t state = v.State(g.variable.element);
    return int(R32(state + g.variable.at)) - int(R32(state + g.scroll.row)) + item.value;
}

bool Inside(std::span<const Point> corners, float x, float y) {
    bool inside = true;
    for (size_t i = 0; i < corners.size(); i++) {
        Point a = corners[i], b = corners[(i + 1) % corners.size()];
        inside &= (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) >= 0;
    }
    return inside;
}

// the smallest item of the group at the place: the desk's things lie over each other's corners
bool Under(const View& v, const Group& g, float x, float y, Hit& hit) {
    float least = INFINITY;
    for (const Item& item : g.items) {
        Box box;
        if (item.is == Is::Askew) {
            if (!Inside(item.corners, x, y)) continue;
        } else if (!v.Find(item, g.active, box) || !box.Has(x, y) || box.Size() >= least) {
            continue;
        }
        least = item.is == Is::Askew ? 0 : box.Size();
        hit = {&g, &item, ValueOf(v, g, item)};
    }
    return least != INFINITY;
}

bool There(const View& v, const Group& g) {
    if (g.screen != v.screen || !v.Takes(g.active)) return false;
    const Gate& gate = g.gate;
    return gate.variable.element < 0 || gate.previous != kNoKey || v.Value(gate.variable) == gate.value;
}

bool Known(int screen) {
    return screen == kMissionLog || std::any_of(std::begin(kGroups), std::end(kGroups),
                                                [&](const Group& g) { return g.screen == screen; });
}

// the group with the keys, which the wheel steps through, and what is under the arrow
const Group* Look(const View& v, float x, float y, Hit& hit) {
    if (v.screen != kMissionLog) {
        for (const Group& g : kGroups) {
            if (!There(v, g)) continue;
            Under(v, g, x, y, hit);
            return &g;
        }
        return nullptr;
    }
    if (There(v, kLogQuestion)) {
        Under(v, kLogQuestion, x, y, hit);
        return &kLogQuestion;
    }
    if (Under(v, kLogCard, x, y, hit)) return &kLogCard;
    // an element of the panel without the keys takes none, though it shows
    const Group* missions = nullptr;
    constexpr Variable kClosed = {2, 124}, kMission = {2, 120};
    int mission = v.Value(kMission);
    if (v.Value(kClosed)) missions = &kLog[std::size(kLog) - 1];
    else if (mission >= 0 && mission + 1 < int(std::size(kLog))) missions = &kLog[mission];
    if (missions && Under(v, *missions, x, y, hit)) return missions;
    return v.Value(kCardPanel.variable) == kCardPanel.value ? &kLogCard : missions;
}

// The pictures of the controller's buttons beside their captions, and what those give. Each set of screens has its own;
// a D-pad's arrows are pictures over it, only those that do something there.
struct Prompt {
    uint32_t picture;  // as Shown's
    Key key;
};
constexpr Prompt kPrompts[] = {
    {0xC0004, kSelect}, {0xC0005, kBackKey}, {0xC000B, kKeyX},  {0xC000C, kKeyY},
    {0xC0007, kUp},     {0xC0008, kRight},   {0xC0009, kDown},  {0xC000A, kLeft},
};
constexpr Prompt kPausePrompts[] = {
    {0x30008, kSelect}, {0x3000B, kUp}, {0x3000C, kRight}, {0x3000D, kDown}, {0x3000E, kLeft},
};

Key Caption(const View& v, float x, float y) {
    constexpr float kGap = 40, kLevel = 14, kArrow = 14;
    std::span<const Prompt> prompts = kPrompts;
    if (v.screen == kPauseScreen) prompts = kPausePrompts;
    Key arrow = kNoKey;
    float nearest = kArrow;
    for (const Shown& p : v.shown) {
        if (p.text) continue;
        auto it = std::find_if(prompts.begin(), prompts.end(), [&](const Prompt& q) { return q.picture == p.picture; });
        if (it == prompts.end()) continue;
        if (it->key < kBackKey) {
            float away = std::hypot(x - (p.box.x0 + p.box.x1) / 2, y - (p.box.y0 + p.box.y1) / 2);
            if (away < nearest) {
                nearest = away;
                arrow = it->key;
            }
            continue;
        }
        Box box = p.box;
        for (const Shown& t : v.shown)
            if (t.text && t.box.x0 > p.box.x0 && t.box.x0 < p.box.x1 + kGap && std::abs(t.box.y0 - p.box.y0) < kLevel)
                box.x1 = std::max(box.x1, t.box.x1);
        if (box.Has(x, y)) return it->key;
    }
    return arrow;
}

// for a screen that reads the controller itself, or asks whose the key is
void Press(Key key) {
    constexpr int kButton[] = {-1, -1, 8, 9, 10, 11, 1, 0, 2, 3};
    game::PressButton(kButton[key]);
}

// an item on its way to be the selected one, and to be chosen when a click asked for it
using Clock = std::chrono::steady_clock;
struct Pending {
    Hit hit;
    bool choose = false;
    Clock::time_point stepped;  // last
};

// the keys from item to item: those of the pause screen are one below the other in a quarter of the screen
std::pair<Key, Key> KeysOf(const Group& g) {
    if (g.items.data() == kPause && multiplayer::PauseInQuarter()) return {kUp, kDown};
    return {g.previous, g.next};
}

// The item's group made the one with the keys, then the item its selected one. The steps' sounds are kept back for one
// at the end.
Step Advance(X86Context& ctx, const View& v, const Hit& hit) {
    const Group& g = *hit.group;
    const Gate& gate = g.gate;
    auto [previous, next] = KeysOf(g);
    g_muted = true;
    Step step = Step::There;
    if (gate.variable.element >= 0)
        step = StepTo(ctx, v, gate.variable, gate.previous, gate.next, {}, gate.value, kAny);
    if (step == Step::There && hit.value != kAny)
        step = StepTo(ctx, v, g.variable, previous, next, g.rows, hit.value, hit.item->also);
    g_muted = false;
    if (step == Step::There && g_sound >= 0) Command(ctx, kPlaySound, 1, uint32_t(g_sound));
    if (step != Step::Busy) g_sound = -1;
    return step;
}

void Menu(X86Context& ctx, uint32_t holder) {
    constexpr auto kDouble = std::chrono::milliseconds(400);  // a double click is not another on what the first one opened
    constexpr auto kHold = std::chrono::milliseconds(1000);   // a click on what still fades in waits for it this long
    constexpr auto kPatience = std::chrono::milliseconds(800);
    constexpr int kNotches = 4;
    static View v;
    static Pending pending;
    static Hit refused;                    // the script does not let it be selected
    static const Group* group = nullptr;   // the one with the keys
    static int screen = -1, notches = 0;
    static Clock::time_point clicked, held;
    static bool opened = false;  // something else has the keys since the last click
    auto time = Clock::now();
    game::MenuMouse m;
    bool open = v.Open(holder);
    if (holder == kPauseHolder) {
        // it is there all the time in play
        bool up = open && (v.screen == kPauseScreen ? R8(kPaused) != 0 : v.Takes(0) && !game::InPlay());
        if (!up) return;
    } else if (!open) {
        // from one screen to the next
        if (v.player && game::TakeMenuMouse(m) && m.select) {
            if (time - clicked >= kDouble) held = time;
            clicked = time;
        }
        return;
    }
    if (v.screen != screen) {
        screen = v.screen;
        group = nullptr;
        pending = {};
        refused = {};
        notches = 0;
        opened = true;
    }
    if (!game::TakeMenuMouse(m)) return;
    v.Look();
    if (holder == kPauseHolder) m.x = game::PausePoint(m.x);
    float x = (m.x - F32(kMargin)) / (F32(kMarginScale) * F32(kFrameScale));
    float y = (m.y - F32(kMargin + 4)) / (F32(kMarginScale + 4) * F32(kFrameScale + 4));
    if (v.screen == kRecompSheet) {
        Key caption = Caption(v, x, y);
        if (m.back) return Send(ctx, v, kBackKey);
        if (caption == kNoKey) return game::PointAt(recomp_menu::Mouse(ctx, x, y, m));
        game::PointAt(true);
        if (!m.select) return;
        if (caption == kBackKey) Send(ctx, v, caption);
        else recomp_menu::Press(ctx, caption);
        return;
    }
    Hit hit;
    const Group* now = Look(v, x, y, hit);
    // the group's element moves something, a list its rows
    bool busy = !now && group && R32(v.State(group->active));
    if (now && now != group) {
        // between the log's panels the arrow itself goes
        if (now != &kLogCard && group != &kLogCard) opened = true;
        group = now;
        notches = 0;
    }
    Key caption = Caption(v, x, y);
    // each player has a quarter of the players' screen: the mouse is only there for its own, once it has one
    if (int port = game::KeyboardPort(); v.screen == kMultiplayer && port >= 0)
        if (int(x >= 320) + 2 * int(y >= 224) != port) caption = kNoKey;
    if (caption != kNoKey) hit = {};
    // pages with nothing but "continue"
    bool page = v.screen == kIntro || v.screen == kEvaluation || (v.screen >= kFirstJournal && v.screen <= kLastJournal);
    if (!busy) game::PointAt(hit.item || caption != kNoKey);
    if (m.moved && v.screen == kMainMenu) Command(ctx, kStayAwake, 0, 0);
    if (m.select || m.back) {
        if (opened && time - clicked < kDouble) m.select = m.back = false;
        else opened = false;
        clicked = time;
    }
    if (m.select && !now && caption == kNoKey && Known(v.screen)) held = time;
    if (now && time - held < kHold) m.select = true;
    if (now) held = {};

    auto send = [&](Key key) {
        if (v.screen == kCustomLayout || v.screen == kMultiplayer) Press(key);
        else Send(ctx, v, key);
    };
    if (m.back) {
        pending = {};
        if (v.screen == kPauseScreen && now && now->active == 1) game::Resume();
        else send(kBackKey);
        return;
    }
    if (m.select && caption != kNoKey) return send(caption);
    if (m.select && page) return send(kSelect);

    notches = std::clamp(notches + m.wheel, -kNotches, kNotches);
    if (notches && (now || !Known(v.screen))) {
        pending = {};
        auto [previous, next] = now ? KeysOf(*now) : std::pair(kNoKey, kNoKey);
        if (previous == kNoKey) previous = kUp;
        if (next == kNoKey) next = kDown;
        send(notches > 0 ? previous : next);
        notches += notches > 0 ? -1 : 1;
        return;
    }

    if (!(hit == refused)) refused = {};
    if (m.select && hit.item) {
        pending = {hit, true, time};
    } else if (m.moved && !pending.choose && hit.item && !(hit == refused) && !(hit == pending.hit)) {
        // a list that scrolls would run away under the arrow: it waits for the click
        const Scroll& scroll = hit.group->scroll;
        bool runs = scroll.rows && int(R32(v.State(hit.group->variable.element) + scroll.count)) > scroll.rows;
        if (!runs) pending = {hit, false, time};
    }
    if (!pending.hit.item) return;
    const Item& item = *pending.hit.item;
    if (item.key != kSelect) {
        if (pending.choose) send(item.key);
        pending = {};
        return;
    }
    int was = v.Value(pending.hit.group->variable);
    Step step = Advance(ctx, v, pending.hit);
    if (v.Value(pending.hit.group->variable) != was) pending.stepped = time;
    bool wait = time - pending.stepped < kPatience;
    if (step == Step::There) {
        if (pending.choose && !v.Takes(pending.hit.group->active) && wait) return;  // it still moves there
        if (pending.choose) send(kSelect);
        pending = {};
    } else if (step == Step::Stuck || !wait) {
        refused = pending.hit;
        pending = {};
        g_sound = -1;
    }
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_00051690);
// the controllers' presses for a set of screens (this = what holds its player), thiscall: the front end's and the pause
// screen's, each frame
X86_FUNC(sub_00051690) {
    uint32_t holder = ctx.ecx;
    __imp__sub_00051690(ctx, base);
    multiplayer::Frame(holder);
    MarginOnScreen(holder);
    recomp_menu::Frame(ctx, holder);
    exit_menu::Frame(ctx, holder);
    Menu(ctx, holder);
}

X86_EXTERN_FUNC(__imp__sub_00050070);
// what the scripts ask of the game, cdecl (command, group, id, count, const uint32_t* args, uint32_t* result)
X86_FUNC(sub_00050070) {
    if (!g_muted || R32(ctx.esp + 4) != kPlaySound) {
        __imp__sub_00050070(ctx, base);
        return;
    }
    g_sound = int(R32(R32(ctx.esp + 20)));
    ctx.eax = 0;
    ctx.esp += 4;
}
