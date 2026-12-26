// RECOMP SETTINGS: the F10 panel's options in the game's own menus. The paper on the wall of the Options screen is one
// more item there, which lights up as the others do, and opens a sheet of paper with the options, after the BONUS list.
//
// Both are screens as the game knows them. Its UI library asks for a screen's file by number; the Options screen's goes
// back with an item added, a copy of one of its own with other pictures (common/sheet_pictures.cpp), and the sheet's is
// written here. The sheet's script only opens and closes it: what its lines say and what the keys do is this file's,
// with the panel's rows (common/menu.h).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "common/menu.h"
#include "common/menu_cursor.h"
#include "common/keyboard_mouse.h"
#include "common/sheet_pictures.h"
#include "game/exit_menu.h"
#include "game/recomp_menu.h"
#include "game/screen_file.h"
#include "game/screens.h"
#include "xdk/hle.h"

namespace {

using kernel::R32;
using kernel::W32;
using namespace screens;
using namespace screen_file;
namespace sheet = game::sheet;

constexpr uint32_t kMainScreen = 0, kOptionsScreen = 1;

constexpr uint32_t kDeskPicture = 0, kBonusPaper = 11, kRedCross = 18;  // of set 0
Picture Painted(uint32_t number, sheet::Cut cut, float x, float y, float w, float h) {
    return PictureAt(number, 0, kLoaded | kBlended, sheet::kWidth, sheet::kHeight, cut, x, y, w, h);
}
Picture Painted(uint32_t number, const sheet::Part& p, float x, float y) {
    return Painted(number, p.cut, x, y, p.cut.w, p.cut.h);
}

// ---- the Options screen with one more item

namespace options {

// the file on the disc, by what its first item, PASSWORDS, has where
constexpr uint32_t kLength = 0x3AA1, kElements = 0x30, kCount = 23;
constexpr uint64_t kHash = 0x10807BC8C02B9A45;
constexpr uint32_t kRoot = 0x1298;                         // the first element's state
constexpr uint32_t kItemFlag = 0x1384, kItemEnd = 0x1470;  // the item's layer's flag, its state, its child's, to here
constexpr uint32_t kItemState = 0x1388 - kItemFlag, kItemLayer = 0x13F8 - kItemFlag, kLitState = 0x13FC - kItemFlag,
                   kLitLayer = 0x146C - kItemFlag;
constexpr uint32_t kChoose = 0x23E9, kChooseEnd = 0x2438;  // what choosing it does, the screen it opens in two places
constexpr uint32_t kChooseScreen[] = {0x241C, 0x2425};
constexpr uint32_t kLastItem[] = {0x3694, 0x36A7};         // the last item's number, for going round
// lights the selected item or not: a part per item, each with what the item is told
constexpr uint32_t kLight = 0x36BF, kFirstPart = 0x49, kLightEnd = 0x385D;
constexpr uint32_t kPartItem = 0x36C7 - kLight, kPartState[] = {0x36E0 - kLight, 0x36F5 - kLight},
                   kPartJump = 0x3703 - kLight;  // from its end to the routine's
constexpr uint8_t kCall = 0x43;

// a copy with the item, an empty one when it is not the file known
File WithItem(const void* data) {
    if (Hash(static_cast<const uint8_t*>(data), kLength) != kHash) return {};
    File f(data, kLength);
    constexpr uint32_t kItem = kCount, kLit = kCount + 1;
    auto elements = f.List<Element>(kElements, kCount);

    uint32_t flags = f.Add(f.List<uint8_t>(kItemFlag, kItemEnd - kItemFlag));
    f.Set(flags + kLitState + kPlace, sheet::kPaper.x);
    f.Set(flags + kLitState + kPlace + 4, sheet::kPaper.y);
    uint32_t paper = f.Add(Painted(kDeskPicture, sheet::kPaper, 0, 0));
    uint32_t sign = f.Add(Painted(kDeskPicture, sheet::kSign, sheet::kSign.x, sheet::kSign.y));
    uint32_t lit_layer = AddLayer(f, flags + kLitLayer, {{kPicture, 0, paper}});
    uint32_t item_layer = AddLayer(f, flags + kItemLayer, {{kChild, kChild, kLit}, {kPicture, 0, sign}});

    uint32_t choose = f.Add(f.List<uint8_t>(kChoose, kChooseEnd - kChoose));
    for (uint32_t at : kChooseScreen) f.Set(choose + at - kChoose, recomp_menu::kScreen << 16);
    auto events = f.List<Event>(elements[1].events, elements[1].event_count);
    for (Event& e : events) {
        if (e.event == kChild) e.code = kLit;
        else if (e.code == kChoose) e.code = choose;
    }
    // each element's list is its own: the library makes pointers of what is in it once an element
    auto lit_events = f.List<Event>(elements[2].events, elements[2].event_count);
    Element item = {flags + kItemState, 1, f.Add(item_layer), uint32_t(events.size()), f.Add(events)};
    Element lit = {flags + kLitState, 1, f.Add(lit_layer), uint32_t(lit_events.size()), f.Add(lit_events)};

    // the part for the new item before the others', whose own jumps stay as they are
    auto part = f.List<uint8_t>(kLight, kFirstPart), others = f.List<uint8_t>(kLight, kLightEnd - kLight);
    part.insert(part.end(), others.begin(), others.end());
    uint32_t light = f.Add(part);
    f.Set(light + kPartItem, uint32_t(recomp_menu::kOptionsItem));
    for (uint32_t at : kPartState) f.Set(light + at, flags + kItemState - kRoot);
    f.Set(light + kPartJump, f.Get<uint32_t>(light + kPartJump) + kFirstPart);
    for (uint32_t at = 0; at + 5 <= kLength; at++)
        if (f.Get<uint8_t>(at) == kCall && f.Get<uint32_t>(at + 1) == kLight) f.Set(at + 1, light);
    for (uint32_t at : kLastItem) f.Set(at, uint32_t(recomp_menu::kOptionsItem));

    Adopt(f, elements[0], kItem, flags);
    elements.push_back(item);
    elements.push_back(lit);
    uint32_t table = f.Add(elements);
    f.Set(0, uint32_t(elements.size()));
    f.Set(4, table);
    return f;
}

}  // namespace options

// ---- the sheet

constexpr int kRows = 13;
constexpr float kTop = 105, kPitch = 20.4f;           // of the rows
constexpr float kLabelX = 88, kLeftEdge = 82, kRightEdge = 546;
constexpr float kTextScale = 0.8f;
constexpr float kOnX = 418, kOffX = 487;              // the middles of the boxes, where the BONUS list has them
constexpr float kValueX = 452, kArrowAway = 78;       // a value's middle, and its arrows' from it
constexpr float kKeyAt[] = {406, 504};                // the middles of a key row's two
constexpr float kBoxSize = 16, kCrossSize = 20, kArrowSize = 14;
constexpr float kTabTop = 79, kTabBottom = 101;
struct Tab {
    float x0, x1;
};
constexpr Tab kTabs[] = {{84, 236}, {250, 296}, {310, 364}};
constexpr float kHintY = 374, kCaptionY = 390;
constexpr size_t kRoom = 60;                          // of a line's letters
constexpr uint16_t kListFont = 0, kCaptionFont = 8;   // of set 9, the first the BONUS list's

struct Colour {
    float r, g, b;
};
constexpr Colour kInk{24, 24, 24}, kChosen{94, 24, 24}, kFaint{58, 58, 56}, kCaptionInk{10, 10, 10};

// a line of text, by the offsets of its parts
struct Line {
    uint32_t state = 0, item = 0, chars = 0;
};
enum Mark { kBoxes, kOnCross, kOffCross, kArrows, kRuled, kMarks };
enum Caption { kBrowse, kChoose, kDefaults, kClear, kGoBack, kCaptions };
constexpr struct {
    const char* text;
    uint32_t button;  // its picture
    Key key;
    float width;
} kCaption[kCaptions] = {
    {"BROWSE", 6, kNoKey, 112}, {"SELECT", 4, kSelect, 104}, {"DEFAULTS", 11, kKeyX, 124}, {"CLEAR", 12, kKeyY, 96},
    {"GO BACK", 5, kBackKey, 106},
};
constexpr int kEnds = 4;

struct Sheet {
    File file;
    Line label[kRows], value[kRows], second[kRows], tab[std::size(kTabs)], hint, caption[kCaptions];
    uint32_t mark[kRows][kMarks] = {};  // flags
    uint32_t tab_rule[std::size(kTabs)] = {}, up = 0, down = 0;
    uint32_t end[kEnds] = {};  // the direction pad's lit ends' pictures
};

// the script's language, as far as opening and closing takes
class Script {
public:
    Script& Op(uint8_t op) { return Byte(op); }
    Script& Push(int32_t v) { return Byte(0x10).Int(v); }
    // the variable at `at` of the state `up` from the stack's top set to what is on it
    Script& Store(int32_t at, int16_t up) { return Byte(0x56).Int(at).Short(up); }
    Script& Active(int32_t on) { return Push(on).Store(4, -3); }
    // shows or hides with all that belongs to it
    Script& Visible(int32_t on) { return Push(on).Op(kCopy).Byte(0x59).Int(0).Short(-4).Byte(0x0A).Store(0, -3); }
    Script& Sound(int32_t sound) { return Op(kCopy).Push(530).Push(sound).Push(1).Op(kNative).Op(kDrop).Op(kDrop); }
    Script& GoTo(uint32_t screen) {
        int32_t id = int32_t(screen << 16);
        return Op(kCopy).Push(id).Byte(0x71).Byte(0).Op(kDrop).Op(kCopy).Push(id).Byte(0x08).Op(kDrop);
    }
    std::vector<uint8_t> Done() {
        Op(0x44);
        return bytes_;
    }

private:
    static constexpr uint8_t kCopy = 0x41, kDrop = 0x42, kNative = 0x0B;
    Script& Byte(uint8_t b) {
        bytes_.push_back(b);
        return *this;
    }
    Script& Short(int16_t v) { return Byte(uint8_t(v)).Byte(uint8_t(v >> 8)); }
    Script& Int(int32_t v) { return Short(int16_t(v)).Short(int16_t(v >> 16)); }
    std::vector<uint8_t> bytes_;
};

class Maker {
public:
    Sheet Make() {
        constexpr uint32_t kHeader = 0x30;
        f_.Add(std::vector<uint8_t>(kHeader));
        elements_.emplace_back();  // the root, whose layers and children come first
        Paper();
        for (int i = 0; i < kRows; i++) RowParts(i);
        for (size_t i = 0; i < std::size(kTabs); i++) TabParts(i);
        constexpr float kSmall = 12, kMarkX = kRightEdge - 8;
        s_.up = Layer_({Mark_(sheet::kUpMark, kMarkX, kTop - 5, kSmall)}, false);
        s_.down = Layer_({Mark_(sheet::kDownMark, kMarkX, kTop + kPitch * kRows + 6, kSmall)}, false);
        s_.hint = Text(kHintY, kCaptionFont);
        for (int i = 0; i < kCaptions; i++) CaptionParts(i);
        Root();
        Finish();
        s_.file = std::move(f_);
        return std::move(s_);
    }

private:
    Entry Picture_(const Picture& p) { return {kPicture, 0, f_.Add(p)}; }
    Entry Mark_(sheet::Cut cut, float x, float y, float size) {
        return Picture_(Painted(kBonusPaper, cut, x - size / 2, y - size / 2, size, size));
    }
    Entry Rule(float x0, float x1, float y, float thick) {
        // from its middle, away from its edges
        constexpr float kIn = 8;
        sheet::Cut cut{sheet::kRule.x + kIn, sheet::kRule.y + kIn, sheet::kRule.w - 2 * kIn, sheet::kRule.h - 2 * kIn};
        return Picture_(Painted(kBonusPaper, cut, x0, y, x1 - x0, thick));
    }
    // a layer of the root's, its flag
    uint32_t Layer_(const std::vector<Entry>& entries, bool shows) {
        uint32_t flag = f_.Add(uint32_t(shows));
        root_layers_.push_back(AddLayer(f_, flag, entries));
        return flag;
    }
    Entry TextEntry(Line& line, float x, float y, uint16_t font) {
        line.chars = f_.Add(std::vector<uint8_t>(kRoom + 4));
        line.item = f_.Add(TextItem{.string = 0, .font = font, .colour = {kInk.r, kInk.g, kInk.b, 254}, .x = x, .y = y});
        texts_.push_back(line);
        return {kText, 0, line.item};
    }
    // an element with one layer
    uint32_t AddElement(const State& state, const std::vector<Entry>& entries) {
        uint32_t at = f_.Add(state), flag = f_.Add(uint32_t(1)), layer = AddLayer(f_, flag, entries);
        elements_.push_back({at, 1, f_.Add(layer), 0, f_.Size()});
        return uint32_t(elements_.size() - 1);
    }
    void Child(uint32_t element) {
        children_.push_back({kChilds, kChild, element});
        Layer_({{kChild, kChild, element}}, true);
    }
    Line Text(float y, uint16_t font) {
        Line line;
        std::vector<Entry> entries = {TextEntry(line, 0, 0, font)};
        State state;
        state.y = y, state.scale[0] = state.scale[1] = kTextScale;
        uint32_t element = AddElement(state, entries);
        line.state = elements_[element].state;
        Child(element);
        return line;
    }

    void Paper() {
        Layer_({Picture_(PictureAt(kBonusPaper, 0, kLoaded, sheet::kWidth, sheet::kHeight, {0, 0, 640, 448}, 0, 0, 640, 448)),
                Picture_(Painted(kBonusPaper, sheet::kHeading, sheet::kHeading.x, sheet::kHeading.y)),
                Picture_(Painted(kBonusPaper, sheet::kColumns, sheet::kColumns.x, sheet::kColumns.y))},
               true);
    }
    void RowParts(int i) {
        float top = kTop + kPitch * float(i), middle = top + kPitch / 2;
        s_.mark[i][kBoxes] = Layer_({Mark_(sheet::kBox, kOnX, middle, kBoxSize), Mark_(sheet::kBox, kOffX, middle, kBoxSize)}, false);
        auto cross = [&](float x) {
            constexpr float kSide = 32;
            return Picture_(PictureAt(kRedCross, 0, kLoaded | kBlended, kSide, kSide, {0, 0, kSide, kSide}, x - kCrossSize / 2,
                                      middle - kCrossSize / 2, kCrossSize, kCrossSize));
        };
        s_.mark[i][kOnCross] = Layer_({cross(kOnX)}, false);
        s_.mark[i][kOffCross] = Layer_({cross(kOffX)}, false);
        s_.mark[i][kArrows] = Layer_({Mark_(sheet::kLeftMark, kValueX - kArrowAway, middle, kArrowSize),
                                      Mark_(sheet::kRightMark, kValueX + kArrowAway, middle, kArrowSize)},
                                     false);
        s_.mark[i][kRuled] = Layer_({Rule(kLeftEdge, kRightEdge, top + kPitch - 2, 0.8f)}, false);
        for (Line* l : {&s_.label[i], &s_.value[i], &s_.second[i]}) *l = Text(top, kListFont);
    }
    void TabParts(size_t i) {
        s_.tab[i] = Text(kTabTop, kListFont);
        s_.tab_rule[i] = Layer_({Rule(kTabs[i].x0, kTabs[i].x1, kTabBottom - 3, 1.6f)}, false);
    }
    // as the game's own screens have them
    void CaptionParts(int i) {
        constexpr float kSide = 32, kButton = 20, kPad = 26, kPadScale = 0.9f;
        std::vector<Entry> entries;
        if (i == kBrowse) {
            auto pad = [&](uint32_t number, float side, sheet::Cut cut, float x, float y) {
                return Picture_(PictureAt(number, kButtons, kLoaded | kBlended, side, side, cut, x * kPadScale, y * kPadScale,
                                          cut.w * kPadScale, cut.h * kPadScale));
            };
            constexpr struct {
                uint32_t number;
                float x, y, w, h;
            } kEnd[kEnds] = {{7, 7.5f, 0, 11, 10}, {8, 16, 8, 10, 11}, {9, 8, 16, 11, 10}, {10, 0, 8, 10, 11}};
            entries.push_back(pad(6, kSide, {0, 0, kPad, kPad}, 0, 0));
            for (int e = 0; e < kEnds; e++) {
                entries.push_back(pad(kEnd[e].number, kSide / 2, {0, 0, kEnd[e].w, kEnd[e].h}, kEnd[e].x, kEnd[e].y));
                s_.end[e] = entries.back().at;
            }
        } else {
            entries.push_back(Picture_(PictureAt(kCaption[i].button, kButtons, kLoaded | kBlended, kSide, kSide,
                                                 {0, 0, kButton, kButton}, 2, 0, 24, 24)));
        }
        entries.push_back(TextEntry(s_.caption[i], 30, 5, kCaptionFont));
        State state;
        state.y = kCaptionY;
        uint32_t element = AddElement(state, entries);
        s_.caption[i].state = elements_[element].state;
        Child(element);
    }
    void Root() {
        std::vector<Event> events = children_;
        auto script = [&](uint16_t event, Script& script) { events.push_back({kOwn, event, f_.Add(script.Done())}); };
        script(kEnter, Script().Active(0).Visible(0));
        script(kLeave, Script().Active(0).Visible(0));
        script(kFocus, Script().Visible(1).Active(1));
        script(kBackKey, Script().Active(0).Sound(kBackSound).GoTo(kOptionsScreen).Active(1));
        elements_[0] = {f_.Add(State()), uint32_t(root_layers_.size()), f_.Add(root_layers_), uint32_t(events.size()),
                        f_.Add(events)};
    }
    void Finish() {
        std::vector<String> strings;
        for (const Line& l : texts_) strings.push_back({1, uint32_t(kRoom), l.chars});
        uint32_t at = f_.Add(strings), table = f_.Add(elements_);
        for (size_t i = 0; i < texts_.size(); i++)
            f_.Set(texts_[i].item, int32_t(at + sizeof(String) * i) - int32_t(texts_[i].item));
        // the last four are a list the others' files have too
        const uint32_t header[] = {uint32_t(elements_.size()), table, uint32_t(strings.size()), at, 0, at, 2, 0x20, 4, 0, 1, 0};
        for (size_t i = 0; i < std::size(header); i++) f_.Set(uint32_t(4 * i), header[i]);
    }

    File f_;
    Sheet s_;
    std::vector<Element> elements_;
    std::vector<uint32_t> root_layers_;
    std::vector<Event> children_;
    std::vector<Line> texts_;
};

const Sheet& TheSheet() {
    static const Sheet s = Maker().Make();
    return s;
}

// ---- what it says

// a panel's capitals as the sheet's list writes them
std::string Written(std::string_view capitals) {
    constexpr std::string_view kKept[] = {"HUD", "HQ", "FXAA", "MSAA", "SSAA", "GTAO", "HDR", "FPS", "DX"}, kSmall[] = {"IN", "OF"};
    auto letter = [](char c) { return c >= 'A' && c <= 'Z'; };
    std::string out(capitals);
    for (size_t i = 0; i < out.size();) {
        size_t end = i;
        while (end < out.size() && letter(capitals[end])) end++;
        std::string_view word = capitals.substr(i, end - i);
        auto among = [&](const auto& words) { return std::find(std::begin(words), std::end(words), word) != std::end(words); };
        if (!among(kKept))
            for (size_t k = i + !among(kSmall); k < end; k++) out[k] = char(out[k] - 'A' + 'a');
        if (word == "DIRECTX") out[end - 1] = 'X';
        i = end + 1;
    }
    return out;
}

constexpr int kTabRow = -1;
constexpr const char* kNoKeyText = "-";
using Clock = std::chrono::steady_clock;

// where the player is on it
struct Place {
    uint32_t data = 0;  // the screen's, 0 while it is not up
    int page = 0;
    std::vector<app::PanelRow> rows;
    int row = 0, first = 0;  // the selected one, or kTabRow, and the one at the top
    int slot = 0;            // a key row's box
    bool capturing = false;
    Clock::time_point defaults{}, quiet{};  // DEFAULTS was asked for until, clicks wait until
    int direction = 0;                      // held, and when it steps again
    Clock::time_point again{};
    int clicked = 0;                        // a value's arrow held under the mouse, -1 or 1
    Clock::time_point click_again{};
};
Place g;

bool Headed(int row) { return g.rows[size_t(row)].kind == app::PanelRow::Heading; }
const app::PanelRow* Selected() { return g.row == kTabRow ? nullptr : &g.rows[size_t(g.row)]; }
int Last() { return int(g.rows.size()) - 1; }
int MostFirst() { return std::max(0, int(g.rows.size()) - kRows); }

void Select(int row) {
    g.row = row;
    g.defaults = {};
    if (row == kTabRow) {
        g.first = 0;
        return;
    }
    // with the heading over it
    int least = row;
    while (least > 0 && Headed(least - 1)) least--;
    g.first = std::clamp(g.first, std::max(0, row - kRows + 1), least);
}

void OpenPage(int page) {
    g.page = page;
    g.rows = app::PanelRows(page);
    g.first = 0;
    g.defaults = {};
}

int FirstRow() {
    int row = 0;
    while (row < Last() && Headed(row)) row++;
    return row;
}

void Put(const Line& line, std::string_view text, Colour c) {
    char* to = static_cast<char*>(kernel::HostPtr(g.data + line.chars));
    size_t n = std::min(text.size(), kRoom);
    std::memcpy(to, text.data(), n);
    to[n] = 0;
    W32(g.data + line.state, n != 0);
    float colour[] = {c.r, c.g, c.b};
    for (uint32_t i = 0; i < 3; i++) WF32(g.data + line.item + uint32_t(offsetof(TextItem, colour)) + 4 * i, colour[i]);
}
void Move(const Line& line, float x, float y) {
    WF32(g.data + line.state + kPlace, x);
    WF32(g.data + line.state + kPlace + 4, y);
}
void Font(const Line& line, uint16_t font) {
    std::memcpy(kernel::HostPtr(g.data + line.item + uint32_t(offsetof(TextItem, font))), &font, sizeof(font));
}

// How far a text's middle is from where it starts. The library centres texts itself, but takes half their height with it.
float Middle(X86Context& ctx, const std::string& text, uint16_t font) {
    constexpr uint32_t kSets = 0x1B8B48, kFontSet = 9;      // tables of 12 bytes: count, names, what is loaded
    constexpr uint32_t kMeasure = 0x9A820;                  // cdecl (letters, text, float* left, top, right, bottom)
    constexpr uint32_t kLetters = 0x24, kLettersScale = 0x38;  // in a font, and in those its scale each way
    static std::map<std::pair<std::string, uint16_t>, float> known;
    if (text.empty()) return 0;
    if (auto it = known.find({text, font}); it != known.end()) return it->second;
    uint32_t loaded = R32(R32(R32(kSets) + 12 * kFontSet + 8) + 4 * font);
    float shown = F32(kFrameScale) * F32(kMarginScale);  // the box is in the frame's pixels
    if (!loaded || !(shown > 0)) return float(text.size()) * 4;
    uint32_t letters = R32(loaded + kLetters), size = (uint32_t(text.size()) + 1 + 15) & ~15u;
    float scale[] = {F32(letters + kLettersScale), F32(letters + kLettersScale + 4)};
    WF32(letters + kLettersScale, kTextScale);
    WF32(letters + kLettersScale + 4, kTextScale);
    ctx.esp -= 16 + size;
    uint32_t box = ctx.esp, chars = box + 16;
    std::memcpy(kernel::HostPtr(chars), text.c_str(), text.size() + 1);
    kernel::CallGuest(ctx, kMeasure, {letters, chars, box, box + 4, box + 8, box + 12});
    float middle = (F32(box) + F32(box + 8)) / 2 / shown;
    ctx.esp += 16 + size;
    WF32(letters + kLettersScale, scale[0]);
    WF32(letters + kLettersScale + 4, scale[1]);
    return known[{text, font}] = middle;
}

void ShowRow(X86Context& ctx, int i) {
    const Sheet& s = TheSheet();
    bool show[kMarks] = {};
    std::string label, value, second;
    Colour label_ink = kInk, value_ink = kInk, second_ink = kInk;
    float top = kTop + kPitch * float(i), value_x = kValueX, second_x = kOffX;
    int index = g.first + i;
    bool heading = false;
    if (index < int(g.rows.size())) {
        const app::PanelRow& row = g.rows[size_t(index)];
        bool chosen = index == g.row;
        label = Written(row.label);
        if (chosen) label_ink = kChosen;
        switch (row.kind) {
            case app::PanelRow::Heading: {
                heading = true;
                label = row.label;
                label_ink = value_ink = second_ink = kFaint;
                show[kRuled] = true;
                const app::PanelRow* next = index < Last() ? &g.rows[size_t(index) + 1] : nullptr;
                bool boxes = false;
                for (int k = index + 1; k <= Last() && !Headed(k); k++) boxes |= g.rows[size_t(k)].kind == app::PanelRow::Toggle;
                if (boxes) value = "ON", second = "OFF", value_x = kOnX;
                if (next && next->kind == app::PanelRow::Keys) {
                    value = "KEY", second = "ALTERNATE";
                    value_x = kKeyAt[0], second_x = kKeyAt[1];
                }
                break;
            }
            case app::PanelRow::Toggle: {
                bool on = app::PanelText(row) == "ON";
                show[kBoxes] = true;
                show[on ? kOnCross : kOffCross] = true;
                break;
            }
            case app::PanelRow::Value:
                show[kArrows] = true;
                value = app::PanelText(row);
                if (!row.name) value = Written(value);
                value_ink = label_ink;
                break;
            case app::PanelRow::Keys: {
                std::vector<std::string> keys = app::PanelKeys(row);
                std::string* texts[] = {&value, &second};
                Colour* inks[] = {&value_ink, &second_ink};
                for (int k = 0; k < 2; k++) {
                    *texts[k] = keys[size_t(k)].empty() ? kNoKeyText : keys[size_t(k)];
                    if (keys[size_t(k)].empty()) *inks[k] = kFaint;
                    if (chosen && k == g.slot) *inks[k] = kChosen;
                    if (chosen && k == g.slot && g.capturing) *texts[k] = "...";
                }
                value_x = kKeyAt[0], second_x = kKeyAt[1];
                break;
            }
        }
    }
    float down = heading ? 4.0f : 0.0f;  // the smaller letters on the same line
    uint16_t font = heading ? kCaptionFont : kListFont;
    for (const Line* l : {&s.label[i], &s.value[i], &s.second[i]}) Font(*l, font);
    Put(s.label[i], label, label_ink);
    Put(s.value[i], value, value_ink);
    Put(s.second[i], second, second_ink);
    Move(s.label[i], kLabelX, top + down);
    Move(s.value[i], value_x - Middle(ctx, value, font), top + down);
    Move(s.second[i], second_x - Middle(ctx, second, font), top + down);
    for (int m = 0; m < kMarks; m++) W32(g.data + s.mark[i][m], show[m]);
}

void ShowCaptions() {
    const Sheet& s = TheSheet();
    const app::PanelRow* row = Selected();
    bool keys = row && row->kind == app::PanelRow::Keys;
    float width = 0;
    auto there = [&](int i) { return i != kClear || keys; };
    for (int i = 0; i < kCaptions; i++) width += there(i) ? kCaption[i].width : 0;
    float x = 320 - width / 2 + 4;
    for (int i = 0; i < kCaptions; i++) {
        bool apply = i == kChoose && row && app::PanelHolds(*row);
        Put(s.caption[i], there(i) ? apply ? "APPLY" : kCaption[i].text : "", kCaptionInk);
        Move(s.caption[i], x, kCaptionY);
        if (there(i)) x += kCaption[i].width;
    }
    // the pad's ends light up in turn, up and down, then the sides
    constexpr float kTurn = 1200;
    float t = float(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count() % int(kTurn));
    float wave = 0.5f + 0.5f * std::sin(t / kTurn * 6.2831853f);
    for (int e = 0; e < kEnds; e++) {
        uint8_t alpha = uint8_t(40 + 215 * (e % 2 ? 1 - wave : wave));
        for (uint32_t c = 0; c < 4; c++) {
            uint32_t corner = s.end[e] + uint32_t(offsetof(Picture, corners) + sizeof(Corner) * c + offsetof(Corner, colour));
            *static_cast<uint8_t*>(kernel::HostPtr(g.data + corner + 3)) = alpha;
        }
    }
}

void Show(X86Context& ctx) {
    const Sheet& s = TheSheet();
    for (int i = 0; i < kRows; i++) ShowRow(ctx, i);
    for (size_t i = 0; i < std::size(kTabs); i++) {
        bool open = int(i) == g.page;
        std::string name = Written(app::PanelPage(int(i)));
        Move(s.tab[i], (kTabs[i].x0 + kTabs[i].x1) / 2 - Middle(ctx, name, kListFont), kTabTop);
        Put(s.tab[i], name, !open ? kFaint : g.row == kTabRow ? kChosen : kInk);
        W32(g.data + s.tab_rule[i], open);
    }
    W32(g.data + s.up, g.first > 0);
    W32(g.data + s.down, g.first < MostFirst());
    const app::PanelRow* row = Selected();
    std::string hint;
    if (g.capturing) hint = "Press a key or a mouse button, Escape cancels";
    else if (Clock::now() < g.defaults) hint = "Once more restores this page's defaults";
    else if (row && app::PanelHolds(*row)) hint = "APPLY makes the change";
    else if (row) hint = app::PanelNote(*row);
    Put(s.hint, hint, kChosen);
    Move(s.hint, 320 - Middle(ctx, hint, kCaptionFont), kHintY);
    ShowCaptions();
}

// ---- what the keys do

void Play(X86Context& ctx, Sound sound) { Command(ctx, kPlaySound, 1, sound); }

void Step(X86Context& ctx, int step) {
    const app::PanelRow* row = Selected();
    if (!row) {
        int pages = app::PanelPages();
        OpenPage((g.page + step + pages) % pages);
    } else if (row->kind == app::PanelRow::Keys) {
        g.slot = 1 - g.slot;
    } else if (row->kind == app::PanelRow::Toggle) {
        // ON is the box to the left
        if ((app::PanelText(*row) == "ON") == (step < 0)) return;
        app::StepPanel(*row, 1);
        return Play(ctx, kTickSound);
    } else {
        app::StepPanel(*row, step);
    }
    Play(ctx, kMoveSound);
}

void Walk(X86Context& ctx, int step) {
    int row = g.row;
    do row += step;
    while (row >= 0 && row <= Last() && Headed(row));
    if (row > Last()) row = kTabRow;
    else if (row < kTabRow) row = Last();
    Select(row);
    Play(ctx, kMoveSound);
}

void Direction(X86Context& ctx, Key key) {
    if (key == kUp || key == kDown) Walk(ctx, key == kDown ? 1 : -1);
    else Step(ctx, key == kRight ? 1 : -1);
}

void Choose(X86Context& ctx) {
    const app::PanelRow* row = Selected();
    if (!row) return Walk(ctx, 1);
    if (row->kind == app::PanelRow::Keys) {
        app::CapturePanelKey(*row, g.slot);
        g.capturing = true;
    } else if (app::PanelHolds(*row)) {
        app::ApplyPanel();
    } else {
        app::StepPanel(*row, 1);
    }
    Play(ctx, kTickSound);
}

void Defaults(X86Context& ctx) {
    constexpr auto kAsked = std::chrono::seconds(4);
    if (Clock::now() < g.defaults) {
        app::RestorePanel(g.page);
        g.defaults = {};
    } else {
        g.defaults = Clock::now() + kAsked;
    }
    Play(ctx, kTickSound);
}

void Clear(X86Context& ctx) {
    const app::PanelRow* row = Selected();
    if (!row || row->kind != app::PanelRow::Keys) return;
    app::ClearPanelKey(*row, g.slot);
    Play(ctx, kTickSound);
}

void Pressed(X86Context& ctx, Key key) {
    if (g.capturing) return;
    if (key != kKeyX) g.defaults = {};
    switch (key) {
        case kUp: case kDown: case kLeft: case kRight: return Direction(ctx, key);
        case kSelect: return Choose(ctx);
        case kKeyX: return Defaults(ctx);
        case kKeyY: return Clear(ctx);
        default: return;
    }
}

// the direction held on a controller or the keyboard, once and then again and again
void Held(X86Context& ctx) {
    constexpr auto kFirst = std::chrono::milliseconds(420), kNext = std::chrono::milliseconds(80);
    constexpr Key kKeys[] = {kUp, kDown, kLeft, kRight};
    game::Directions d = game::TakeDirections();
    auto now = Clock::now();
    if (d.pressed & game::kYPressed) Pressed(ctx, kKeyY);
    for (int i = 0; i < 4; i++) {
        if (!(d.pressed >> i & 1)) continue;
        Pressed(ctx, kKeys[i]);
        g.direction = i;
        g.again = now + kFirst;
    }
    if (!(d.held >> g.direction & 1) || now < g.again) return;
    const app::PanelRow* row = Selected();
    bool sideways = kKeys[g.direction] == kLeft || kKeys[g.direction] == kRight;
    if (sideways && (!row || row->kind != app::PanelRow::Value)) return;
    Pressed(ctx, kKeys[g.direction]);
    g.again = now + kNext;
}

void Open(uint32_t data) {
    g.data = data;
    g.row = 0;
    g.slot = 0;
    g.capturing = false;
    OpenPage(g.page);
    Select(FirstRow());
    game::TakeDirections();
}

// ---- the files

bool IsSheet(uint32_t entry) { return entry && !R16(entry) && R16(entry + 2) == recomp_menu::kScreen && R32(entry + 8); }

}  // namespace

namespace recomp_menu {

void Frame(X86Context& ctx, uint32_t holder) {
    if (holder == kPauseHolder) return;
    uint32_t entry = Current(holder);
    if (!IsSheet(entry)) {
        if (g.capturing || g.data) app::DropPanel();
        g.capturing = false;
        g.data = 0;
        return;
    }
    if (g.data != R32(entry + 8)) Open(R32(entry + 8));
    if (g.capturing && (app::PollPanelCapture() || !app::Capturing())) {
        constexpr auto kQuiet = std::chrono::milliseconds(350);
        g.capturing = false;
        // the key just bound is for nothing else until it is let go, nor is a click
        g.quiet = Clock::now() + kQuiet;
        game::ReleaseInput();
        Play(ctx, kTickSound);
    }
    Held(ctx);
    Show(ctx);
}

void Press(X86Context& ctx, Key key) {
    if (g.data) Pressed(ctx, key);
}

bool Mouse(X86Context& ctx, float x, float y, const game::MenuMouse& m) {
    constexpr auto kFirst = std::chrono::milliseconds(420), kNext = std::chrono::milliseconds(70);
    if (!g.data || g.capturing) return false;
    auto now = Clock::now();
    bool click = m.select && now >= g.quiet;
    if (now < g.quiet) return false;
    if (m.wheel) {
        g.defaults = {};
        if (MostFirst()) {
            // the paper moves under the arrow, and what comes to lie there is the selected one
            g.first = std::clamp(g.first - m.wheel, 0, MostFirst());
            if (g.row != kTabRow) g.row = std::clamp(g.row, g.first, g.first + kRows - 1);
            while (g.row != kTabRow && Headed(g.row)) g.row++;
        } else {
            Walk(ctx, m.wheel > 0 ? -1 : 1);
            return false;
        }
    }
    for (size_t i = 0; i < std::size(kTabs); i++) {
        constexpr float kAround = 6;
        if (y < kTabTop - 4 || y >= kTabBottom || x < kTabs[i].x0 - kAround || x >= kTabs[i].x1 + kAround) continue;
        if (click && g.page != int(i)) {
            OpenPage(int(i));
            Select(FirstRow());
            Play(ctx, kMoveSound);
        }
        return true;
    }
    if (g.clicked && m.held) {
        if (now >= g.click_again) {
            Step(ctx, g.clicked);
            g.click_again = now + kNext;
        }
        return true;
    }
    g.clicked = 0;
    int row = g.first + int(std::floor((y - kTop) / kPitch));
    if (y < kTop || row >= g.first + kRows || row > Last() || x < kLeftEdge || x > kRightEdge || Headed(row)) return false;
    const app::PanelRow& r = g.rows[size_t(row)];
    if ((m.moved || m.wheel || click) && row != g.row) {
        g.row = row;
        g.defaults = {};
        Play(ctx, kMoveSound);
    }
    if (r.kind == app::PanelRow::Keys) {
        float middle = (kKeyAt[0] + kKeyAt[1]) / 2, start = 2 * kKeyAt[0] - middle;
        if (x < start) return false;
        if (m.moved || click) g.slot = x > middle;
        if (click) Choose(ctx);
        return true;
    }
    if (r.kind == app::PanelRow::Toggle) {
        constexpr float kNear = 14;
        bool on = std::abs(x - kOnX) < kNear, off = std::abs(x - kOffX) < kNear;
        if (click && (on || off)) Step(ctx, on ? -1 : 1);
        else if (click) Choose(ctx);
        return true;
    }
    // a value: its left half steps down, its right one up
    if (std::abs(x - kValueX) > kArrowAway + 12) return false;
    if (click) {
        g.clicked = x < kValueX ? -1 : 1;
        g.click_again = now + kFirst;
        Step(ctx, g.clicked);
    }
    return true;
}

}  // namespace recomp_menu

X86_EXTERN_FUNC(__imp__sub_00051BD0);
// a screen's file, cdecl (group, id): the pointer the library frees when it is done with the screen
X86_FUNC(sub_00051BD0) {
    uint32_t group = R16(ctx.esp + 4), id = R16(ctx.esp + 8);
    if (group == 0 && id == recomp_menu::kScreen) {
        ctx.eax = Copied(ctx, TheSheet().file);
        ctx.esp += 4;
        return;
    }
    __imp__sub_00051BD0(ctx, base);
    if (group != 0 || (id != kOptionsScreen && id != kMainScreen) || !ctx.eax) return;
    uint32_t game = ctx.eax;
    const void* data = kernel::HostPtr(game);
    if (uint32_t ours = Copied(ctx, id == kMainScreen ? exit_menu::WithQuestion(data) : options::WithItem(data))) {
        kernel::CallGuest(ctx, kRelease, {game});
        ctx.eax = ours;
    } else {
        ctx.eax = game;
    }
}

X86_EXTERN_FUNC(__imp__sub_0004F0B0);
// a key for the screen that is up, cdecl (player, controller from 1, key, count, const float* values, 0). The sheet's
// script knows only the way back; the directions and Y come from what is held (Held).
X86_FUNC(sub_0004F0B0) {
    uint32_t entry = CurrentOf(R32(ctx.esp + 4)), key = R32(ctx.esp + 12), values = R32(ctx.esp + 20);
    if (exit_menu::Press(ctx, R32(ctx.esp + 4), key, values ? F32(values) : 0)) {
        ctx.eax = 0;
        ctx.esp += 4;
        return;
    }
    if (!IsSheet(entry) || (key == kBackKey && !g.capturing)) {
        __imp__sub_0004F0B0(ctx, base);
        return;
    }
    uint32_t root = R32(R32(R32(entry + 8) + 4));
    bool takes = g.data && R32(root + kActive);
    if (takes && (key == kSelect || key == kKeyX)) Pressed(ctx, Key(key));
    ctx.eax = 0;
    ctx.esp += 4;
}
