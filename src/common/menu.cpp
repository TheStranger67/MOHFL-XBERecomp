// The settings panel on F10, or Back + Start on a controller: the port's mouse settings, the SDK's display settings
// and the keyboard's bindings. Each change applies and is saved at once, but the display mode, monitor, resolution and
// renderer, which wait for Apply. The game keeps running behind the panel without its input (game_info.cpp). The
// game's own menus have the same rows, on a screen of theirs (src/game/recomp_menu.cpp).
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <imgui.h>

#include "app/app.h"
#include "common/aspect.h"
#include "common/keyboard_mouse.h"
#include "common/menu.h"
#include "common/options.h"
#include "common/picture.h"
#include "common/post_fx.h"
#include "common/prompts.h"
#include "gpu/backend.h"
#include "gpu/backend_common.h"

namespace app {

namespace {

std::atomic<bool> g_open{false};
std::atomic<bool> g_opened{false};  // just opened: the panel takes the keyboard and controller focus

// olive drab and brass
constexpr ImVec4 kPanelBg{0.05f, 0.06f, 0.04f, 0.94f};
constexpr ImVec4 kBorder{0.56f, 0.52f, 0.32f, 0.85f};
constexpr ImVec4 kText{0.90f, 0.89f, 0.80f, 1.0f};
constexpr ImVec4 kHighlight{0.26f, 0.30f, 0.14f, 1.0f};
constexpr ImVec4 kHeading{0.85f, 0.75f, 0.42f, 1.0f};
constexpr ImVec4 kDim{0.62f, 0.62f, 0.52f, 1.0f};
constexpr ImVec4 kTab{0.11f, 0.13f, 0.08f, 1.0f};
constexpr ImVec4 kTabHovered{0.18f, 0.21f, 0.11f, 1.0f};
constexpr ImVec4 kButton{0.16f, 0.18f, 0.10f, 1.0f};
// lighter than the highlight, so it shows on a selected row
constexpr ImVec4 kButtonHovered{0.38f, 0.42f, 0.20f, 1.0f};
constexpr ImVec4 kLine{0.85f, 0.75f, 0.42f, 0.35f};
constexpr std::pair<ImGuiCol, ImVec4> kPanelColors[] = {
    {ImGuiCol_WindowBg, kPanelBg}, {ImGuiCol_Border, kBorder}, {ImGuiCol_Text, kText},
    {ImGuiCol_Header, kHighlight}, {ImGuiCol_HeaderHovered, kHighlight}, {ImGuiCol_HeaderActive, kHighlight},
    {ImGuiCol_Button, kButton}, {ImGuiCol_ButtonHovered, kButtonHovered}, {ImGuiCol_ButtonActive, kButtonHovered},
    {ImGuiCol_FrameBg, kTab}, {ImGuiCol_FrameBgHovered, kTabHovered}, {ImGuiCol_FrameBgActive, kHighlight},
    {ImGuiCol_ScrollbarGrab, kHighlight}, {ImGuiCol_ScrollbarGrabHovered, kButtonHovered},
    {ImGuiCol_ScrollbarGrabActive, kHeading}, {ImGuiCol_Separator, kLine}, {ImGuiCol_NavHighlight, kHeading},
};

constexpr uint32_t kAnisoValues[] = {0, 2, 4, 8, 16};
const char* const kAnisoNames[] = {"OFF", "2x", "4x", "8x", "16x"};
constexpr uint32_t kFpsCaps[] = {30, 60, 75, 90, 120, 144, 165, 240, 360, kFpsCapRefresh, 0};

int StepIndex(int index, int step, int count) {
    if (count <= 0) return 0;
    index = (index + step) % count;
    return index < 0 ? index + count : index;
}

int NearestIndex(const uint32_t* values, int count, uint32_t value) {
    int best = 0;
    uint32_t best_d = UINT32_MAX;
    for (int i = 0; i < count; i++) {
        uint32_t d = values[i] > value ? values[i] - value : value - values[i];
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

// index nearest value, stepped first
template <size_t N>
int StepTable(const uint32_t (&values)[N], uint32_t& value, int step) {
    int i = NearestIndex(values, int(N), value);
    if (step) {
        i = StepIndex(i, step, int(N));
        value = values[i];
    }
    return i;
}

// value clamped to lo to hi, stepped by inc through the values StepIndex wraps over
int StepRange(int value, int lo, int hi, int inc, int step) {
    int count = (hi - lo) / inc + 1;
    return lo + inc * StepIndex((std::clamp(value, lo, hi) - lo) / inc, step, count);
}

// a monitor's modes smallest first, so Left steps down
std::vector<Mode> FindModes(void* monitor) {
    std::vector<Mode> modes;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    const wchar_t* device = GetMonitorInfoW(static_cast<HMONITOR>(monitor), &mi) ? mi.szDevice : nullptr;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(device, i, &dm); i++) {
        if (dm.dmBitsPerPel < 32 || dm.dmPelsWidth < 640) continue;
        Mode m{dm.dmPelsWidth, dm.dmPelsHeight};
        auto same = [&](const Mode& o) { return o.width == m.width && o.height == m.height; };
        if (std::none_of(modes.begin(), modes.end(), same)) modes.push_back(m);
    }
    std::sort(modes.begin(), modes.end(), [](const Mode& a, const Mode& b) {
        return a.width != b.width ? a.width < b.width : a.height < b.height;
    });
    return modes;
}

const std::vector<Mode>& Modes(void* monitor) {
    static void* of = nullptr;
    static std::vector<Mode> modes;
    if (modes.empty() || monitor != of) modes = FindModes(of = monitor);
    return modes;
}

void Section(const char* title) {
    float em = ImGui::GetFontSize();
    ImGui::Dummy(ImVec2(0, em * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, kHeading);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, em * 0.2f));
}

constexpr float kValueEms = 14.0f;  // the value column's width
constexpr float kFontPixels = 13.0f;  // ImGui's own font is drawn for this height

// a row's place and size: the label left, the value block (an arrow each side of the value) right
struct RowBox {
    float em;
    float row_w;
    float row_h;
    float value_w;
    float block_w;
    float row_x;
    float row_y;
};

RowBox MeasureRow() {
    const ImGuiStyle& style = ImGui::GetStyle();
    RowBox box;
    box.em = ImGui::GetFontSize();
    box.row_w = ImGui::GetContentRegionAvail().x;
    box.row_h = ImGui::GetFrameHeight();
    box.value_w = box.em * kValueEms;
    box.block_w = box.row_h * 2 + box.value_w + style.ItemSpacing.x * 2;
    box.row_x = ImGui::GetCursorPosX();
    box.row_y = ImGui::GetCursorPosY();
    return box;
}

void RowLabel(const RowBox& box, const char* label) {
    ImGui::SetCursorPos(ImVec2(box.row_x + ImGui::GetStyle().ItemInnerSpacing.x, box.row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
}

// the cursor back to the row's start, then past the whole row
void EndRow(const RowBox& box) {
    ImGui::SetCursorPos(ImVec2(box.row_x, box.row_y));
    ImGui::Dummy(ImVec2(box.row_w, box.row_h));
}

void FillItem() {
    ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                              ImGui::GetColorU32(ImGuiCol_Header));
}

// label left, arrows and value right, the row is the only nav stop; returns the step asked for
int OptionRow(const char* label, const char* value) {
    const ImGuiStyle& style = ImGui::GetStyle();
    RowBox box = MeasureRow();
    ImGui::PushID(label);
    int step = 0;
    ImGui::Selectable("##row", false, ImGuiSelectableFlags_AllowOverlap, ImVec2(box.row_w, box.row_h));
    if (ImGui::IsItemFocused()) {
        FillItem();
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft)) step = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight)) step = 1;
    }
    RowLabel(box, label);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav | ImGuiItemFlags_ButtonRepeat, true);  // held arrows keep stepping
    float block_x = box.row_x + box.row_w - box.block_w;
    ImGui::SetCursorPos(ImVec2(block_x, box.row_y));
    if (ImGui::ArrowButton("##dec", ImGuiDir_Left)) step = -1;
    float value_x = block_x + box.row_h + style.ItemSpacing.x;
    float pad = (box.value_w - ImGui::CalcTextSize(value).x) * 0.5f;
    ImGui::SetCursorPos(ImVec2(value_x + std::max(pad, 0.0f), box.row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(value);
    ImGui::SetCursorPos(ImVec2(value_x + box.value_w + style.ItemSpacing.x, box.row_y));
    if (ImGui::ArrowButton("##inc", ImGuiDir_Right)) step = 1;
    ImGui::PopItemFlag();
    ImGui::PopID();
    EndRow(box);
    return step;
}

const char* OnOff(bool on) { return on ? "ON" : "OFF"; }

// saves, and applies a display change
void Changed(bool display) {
    if (display) ApplyDisplay();
    Save();
}

enum RowId { kMouseLook, kSensitivity, kInvertMouse, kPadCombo, kDisplayMode, kResolution, kRenderResolution, kVsync, kMaxFps,
             kAniso, kAspect, kFieldOfView, kDrawDistance, kAntiAliasing, kAmbientOcclusion, kGamma, kXboxContrast, kQuickTapFire, kAimDownSights, kWalkAiming,
             kPrompts, kMenuMouse, kMonitor, kRenderer, kHdrOutput, kBrightness, kContrast, kColorblind, kFpsCounter,
             kGarandReload };

enum class Kind { Heading, Value, Bind };
struct Row {
    Kind kind;
    int id;  // a bind row's keyboard action
    const char* label;
};

constexpr Row kMouseRows[] = {
    {Kind::Heading, -1, "MOUSE"},
    {Kind::Value, kMouseLook, "MOUSE AIM"},
    {Kind::Value, kSensitivity, "MOUSE SENSITIVITY"},
    {Kind::Value, kInvertMouse, "INVERT Y AXIS"},
    {Kind::Value, kMenuMouse, "MOUSE IN MENUS"},
    {Kind::Heading, -1, "CONTROLLER"},
    {Kind::Value, kPadCombo, "BACK + START OPENS THIS PANEL"},
    {Kind::Value, kPrompts, "BUTTON PROMPTS"},
    {Kind::Heading, -1, "GAMEPLAY"},
    {Kind::Value, kGarandReload, "M1 GARAND EARLY RELOAD"},
    {Kind::Value, kQuickTapFire, "QUICK TAP FIRE"},
    {Kind::Value, kAimDownSights, "AIM DOWN SIGHTS"},
    {Kind::Value, kWalkAiming, "WALK WHILE AIMING"},
};

constexpr Row kVideoRows[] = {
    {Kind::Heading, -1, "DISPLAY"},
    {Kind::Value, kDisplayMode, "DISPLAY MODE"},
    {Kind::Value, kMonitor, "MONITOR"},
    {Kind::Value, kResolution, "RESOLUTION"},
    {Kind::Value, kAspect, "ASPECT RATIO"},
    {Kind::Value, kFieldOfView, "FIELD OF VIEW"},
    {Kind::Value, kRenderResolution, "RENDER RESOLUTION"},
    {Kind::Value, kVsync, "VERTICAL SYNC"},
    {Kind::Value, kMaxFps, "MAX FRAME RATE"},
    {Kind::Value, kFpsCounter, "FPS COUNTER"},
    {Kind::Value, kHdrOutput, "HDR OUTPUT"},
    {Kind::Heading, -1, "GRAPHICS"},
    {Kind::Value, kRenderer, "RENDERER"},
    {Kind::Value, kDrawDistance, "DOUBLE DRAW DISTANCE"},
    {Kind::Value, kGamma, "GAMMA"},
    {Kind::Value, kBrightness, "BRIGHTNESS"},
    {Kind::Value, kContrast, "CONTRAST"},
    {Kind::Value, kXboxContrast, "XBOX CONTRAST"},
    {Kind::Value, kColorblind, "COLORBLIND MODE"},
    {Kind::Value, kAntiAliasing, "ANTI-ALIASING"},
    {Kind::Value, kAmbientOcclusion, "AMBIENT OCCLUSION"},
    {Kind::Value, kAniso, "ANISOTROPIC FILTERING"},
};

const std::vector<Row>& KeyRows() {
    static const std::vector<Row> list = [] {
        std::vector<Row> out = {{Kind::Heading, -1, "KEYBOARD AND MOUSE"}};
        size_t count = 0;
        const game::Action* actions = game::Actions(&count);
        for (size_t i = 0; i < count; i++) out.push_back({Kind::Bind, int(i), actions[i].label});
        return out;
    }();
    return list;
}

const char* const kPages[] = {"MOUSE & CONTROLLER", "KEYS", "VIDEO"};
constexpr int kMousePage = 0;
constexpr int kKeysPage = 1;
constexpr int kVideoPage = 2;

std::vector<Row> PageRows(int page) {
    switch (page) {
        case kMousePage: return {std::begin(kMouseRows), std::end(kMouseRows)};
        case kVideoPage: return {std::begin(kVideoRows), std::end(kVideoRows)};
        default: return KeyRows();
    }
}

// the setting an ON / OFF row flips, nullptr for any other row
bool* ToggleFlag(Settings& s, int id) {
    game::Options& o = game::Opt();
    switch (id) {
        case kMouseLook: return &o.mouse_look;
        case kInvertMouse: return &o.invert_mouse;
        case kMenuMouse: return &o.menu_mouse;
        case kPadCombo: return &o.pad_panel_combo;
        case kGarandReload: return &o.garand_reload;
        case kQuickTapFire: return &o.quick_tap_fire;
        case kAimDownSights: return &o.aim_down_sights;
        case kWalkAiming: return &o.walk_while_aiming;
        case kXboxContrast: return &o.xbox_contrast;
        case kDrawDistance: return &o.double_distance;
        case kVsync: return &s.vsync;
        case kHdrOutput: return &s.hdr_output;
        case kFpsCounter: return &o.fps_counter;
        default: return nullptr;
    }
}

bool DisplayRow(int id) { return id == kDisplayMode || id == kMonitor || id == kResolution || id == kRenderer; }

void* WindowMonitor() { return MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY); }

// which of `all` the settings are for: the one the game is on, or a held choice's
int MonitorIndex(const std::vector<Monitor>& all, const Settings& s) {
    void* on = WindowMonitor();
    for (size_t i = 0; i < all.size(); i++)
        if (&s == &Get() ? all[i].handle == on : all[i].id == s.monitor) return int(i);
    return 0;
}

void* MonitorOf(const Settings& s) {
    std::vector<Monitor> all = Monitors();
    return all.empty() ? WindowMonitor() : all[size_t(MonitorIndex(all, s))].handle;
}

std::string WindowMonitorId() {
    std::vector<Monitor> all = Monitors();
    return all.empty() ? "" : all[size_t(MonitorIndex(all, Get()))].id;
}

void StepMonitor(Settings& s, int step, char (&text)[64]) {
    std::vector<Monitor> all = Monitors();
    int i = MonitorIndex(all, s);
    if (step && !all.empty()) {
        i = StepIndex(i, step, int(all.size()));
        s.monitor = all[size_t(i)].id;
        // a resolution this one does not have, or its desktop's, becomes its desktop's
        void* monitor = all[size_t(i)].handle;
        Mode desktop = Desktop(monitor);
        auto same = [&](const Mode& m) { return m.width == s.width && m.height == s.height; };
        const std::vector<Mode>& modes = Modes(monitor);
        if (same(desktop) || std::none_of(modes.begin(), modes.end(), same)) s.width = s.height = 0;
    }
    bool named = !all.empty() && !all[size_t(i)].name.empty();
    std::snprintf(text, sizeof(text), "%d: %s", i + 1, named ? all[size_t(i)].name.c_str() : "DISPLAY");
}

// those that start on this PC, stepped through in this order
void StepRenderer(Settings& s, int step, char (&text)[64]) {
    constexpr struct {
        Renderer renderer;
        const char* name;
        bool (*runs)();
    } kRenderers[] = {{Renderer::D3D12, "DIRECTX 12", gpu::D3D12Supported},
                      {Renderer::D3D11, "DIRECTX 11", [] { return true; }},
                      {Renderer::Vulkan, "VULKAN", gpu::VulkanSupported}};
    constexpr int kCount = int(std::size(kRenderers));
    int i = 0;
    while (i < kCount - 1 && kRenderers[i].renderer != s.renderer) i++;
    if (step) {
        do i = StepIndex(i, step, kCount);
        while (!kRenderers[i].runs());
        s.renderer = kRenderers[i].renderer;
    }
    std::snprintf(text, sizeof(text), "%s", kRenderers[i].name);
}

// the mode shown, stepped first when step is not zero
Mode StepResolution(Settings& s, int step) {
    void* monitor = MonitorOf(s);
    const std::vector<Mode>& modes = Modes(monitor);
    Mode desktop = Desktop(monitor);
    Mode m = s.width && s.height ? Mode{s.width, s.height} : desktop;
    int i = 0;
    for (size_t k = 0; k < modes.size(); k++)
        if (modes[k].width == m.width && modes[k].height == m.height) i = int(k);
    if (step && !modes.empty()) {
        m = modes[size_t(StepIndex(i, step, int(modes.size())))];
        // the desktop's own mode is kept as 0, which follows the desktop
        bool native = m.width == desktop.width && m.height == desktop.height;
        s.width = native ? 0 : m.width;
        s.height = native ? 0 : m.height;
    }
    return m;
}

// a choice kept by name, stepped first
template <size_t N>
void StepChoice(const char* const (&names)[N], uint32_t& index, int step, char (&text)[64]) {
    int i = std::min(int(index), int(N) - 1);
    if (step) index = uint32_t(i = StepIndex(i, step, int(N)));
    std::snprintf(text, sizeof(text), "%s", names[i]);
    for (char* c = text; *c; c++) *c = char(std::toupper(uint8_t(*c)));
}

// 0.50 to 2.00 in steps of 0.05
void StepTone(uint32_t& percent, int step, char (&text)[64]) {
    if (step) percent = uint32_t(StepRange(int(percent), int(game::kToneLeast), int(game::kToneMost), 5, step));
    std::snprintf(text, sizeof(text), "%.2f", percent / 100.0);
}

// the rows that are no ON / OFF, stepped first
void StepValueRow(int id, int step, Settings& s, char (&text)[64]) {
    game::Options& o = game::Opt();
    switch (id) {
        case kSensitivity:
            // 0.1 to 5.0 in steps of 0.1
            if (step) o.mouse_sensitivity = uint32_t(StepRange(int(o.mouse_sensitivity), 10, 500, 10, step));
            std::snprintf(text, sizeof(text), "%.1f", o.mouse_sensitivity / 100.0);
            break;
        case kDisplayMode: {
            static const char* const kModes[] = {"FULLSCREEN", "BORDERLESS", "WINDOWED"};
            int count = int(std::size(kModes));
            if (step) s.display_mode = DisplayMode(StepIndex(int(s.display_mode), step, count));
            std::snprintf(text, sizeof(text), "%s", kModes[std::min(int(s.display_mode), count - 1)]);
            break;
        }
        case kMonitor:
            StepMonitor(s, step, text);
            break;
        case kRenderer:
            StepRenderer(s, step, text);
            break;
        case kResolution: {
            Mode m = StepResolution(s, step);
            std::snprintf(text, sizeof(text), "%ux%u", m.width, m.height);
            break;
        }
        case kRenderResolution: {
            // 20% to 200% in steps of 5
            if (step) s.render_percent = uint32_t(StepRange(int(s.render_percent), 20, 200, 5, step));
            Mode out = Output();
            std::snprintf(text, sizeof(text), "%u%% (%ux%u)", s.render_percent, out.width * s.render_percent / 100,
                          out.height * s.render_percent / 100);
            break;
        }
        case kMaxFps: {
            uint32_t cap = kFpsCaps[StepTable(kFpsCaps, s.fps_cap, step)];
            if (cap == kFpsCapRefresh) std::snprintf(text, sizeof(text), "REFRESH RATE");
            else if (cap) std::snprintf(text, sizeof(text), "%u", cap);
            else std::snprintf(text, sizeof(text), "UNLIMITED");
            break;
        }
        case kAniso:
            std::snprintf(text, sizeof(text), "%s", kAnisoNames[StepTable(kAnisoValues, s.aniso, step)]);
            break;
        case kAspect: {
            int count = int(game::kAspectCount);
            int i = std::min(int(o.aspect), count - 1);
            if (step) o.aspect = uint32_t(i = StepIndex(i, step, count));
            std::snprintf(text, sizeof(text), "%s", game::kAspects[i].name);
            for (char& c : text) c = char(std::toupper(uint8_t(c)));
            break;
        }
        case kFieldOfView: {
            // the game's own is kept as such, to stay so at another aspect ratio
            constexpr int kLeast = int(game::kLeastView), kMost = int(game::kWidestView);
            int own = int(std::lround(game::GameView()));
            int view = o.field_of_view ? std::clamp(int(o.field_of_view), kLeast, kMost) : own;
            if (step) {
                view = StepRange(view, kLeast, kMost, 1, step);
                o.field_of_view = view == own ? 0 : uint32_t(view);
            }
            std::snprintf(text, sizeof(text), view == own ? "%d (DEFAULT)" : "%d", view);
            break;
        }
        case kGamma:
            StepTone(o.gamma, step, text);
            break;
        case kBrightness:
            StepTone(o.brightness, step, text);
            break;
        case kContrast:
            StepTone(o.contrast, step, text);
            break;
        case kColorblind:
            StepChoice(game::kColorblindModes, o.colorblind_mode, step, text);
            break;
        case kPrompts:
            StepChoice(game::kButtonPrompts, o.button_prompts, step, text);
            break;
        case kAntiAliasing:
            StepChoice(game::kAntiAliasing, o.anti_aliasing, step, text);
            break;
        case kAmbientOcclusion:
            StepChoice(game::kAmbientOcclusionShown, o.ambient_occlusion, step, text);
            break;
    }
}

// steps the value first when step is not zero; a change to the live settings applies and saves
std::string RowText(int id, int step, Settings& s = Get()) {
    char text[64] = "";
    if (bool* on = ToggleFlag(s, id)) {
        if (step) *on = !*on;
        std::snprintf(text, sizeof(text), "%s", OnOff(*on));
    } else {
        StepValueRow(id, step, s, text);
    }
    if (step && &s == &Get()) Changed(DisplayRow(id));
    return text;
}

constexpr const char* kUnbound = "UNBOUND";

std::string KeyText(std::string keys) {
    if (keys.empty()) return kUnbound;
    for (char& c : keys) c = c == ',' ? '/' : char(std::toupper(uint8_t(c)));
    return keys;
}

void RestoreDefaults(int page) {
    game::Options& o = game::Opt();
    const game::Options options;
    Settings& s = Get();
    const Settings settings;
    switch (page) {
        case kMousePage:
            o.mouse_look = options.mouse_look;
            o.mouse_sensitivity = options.mouse_sensitivity;
            o.invert_mouse = options.invert_mouse;
            o.menu_mouse = options.menu_mouse;
            o.pad_panel_combo = options.pad_panel_combo;
            o.button_prompts = options.button_prompts;
            o.garand_reload = options.garand_reload;
            o.quick_tap_fire = options.quick_tap_fire;
            o.aim_down_sights = options.aim_down_sights;
            o.walk_while_aiming = options.walk_while_aiming;
            Save();
            break;
        case kVideoPage:
            s.display_mode = settings.display_mode;
            // without a choice the game is where the window is, and starts on the primary monitor: back there
            if (!s.monitor.empty())
                for (const Monitor& m : Monitors())
                    if (m.primary) s.monitor = m.id;
            s.renderer = settings.renderer;
            s.width = settings.width;
            s.height = settings.height;
            s.render_percent = settings.render_percent;
            s.vsync = settings.vsync;
            s.fps_cap = settings.fps_cap;
            o.fps_counter = options.fps_counter;
            s.hdr_output = settings.hdr_output;
            s.aniso = settings.aniso;
            o.aspect = options.aspect;
            o.field_of_view = options.field_of_view;
            o.double_distance = options.double_distance;
            o.gamma = options.gamma;
            o.brightness = options.brightness;
            o.contrast = options.contrast;
            o.colorblind_mode = options.colorblind_mode;
            o.xbox_contrast = options.xbox_contrast;
            o.anti_aliasing = options.anti_aliasing;
            o.ambient_occlusion = options.ambient_occlusion;
            Changed(true);
            break;
        case kKeysPage:
            game::ResetBindings();
            break;
    }
}

// the row being bound, -1 when idle; its keys must be released before the next press binds
std::atomic<int> g_capture{-1};
int g_capture_slot = 0;  // its box: 0 the key, 1 the alternate
int g_hovered_box = -1;  // the box under the mouse or focused with a key in it, this frame
bool g_capture_armed = false;
int g_capture_done = 0;  // frame of the last bind, the key that bound must not start another
int g_page = kMousePage;
// the display mode, monitor, resolution and renderer wait for Apply, as Windows' display settings do; closing drops them
bool g_display_held = false;
Settings g_display;  // the held ones

void HoldDisplay(int id, int step) {
    const Settings& s = Get();
    if (!g_display_held) {
        g_display.display_mode = s.display_mode;
        g_display.monitor = WindowMonitorId();
        g_display.width = s.width;
        g_display.height = s.height;
        g_display.renderer = s.renderer;
    }
    RowText(id, step, g_display);
    g_display_held = g_display.display_mode != s.display_mode || g_display.monitor != WindowMonitorId() ||
                     g_display.width != s.width || g_display.height != s.height || g_display.renderer != s.renderer;
}

void Apply() {
    Settings& s = Get();
    bool moved = g_display.monitor != WindowMonitorId();
    // another renderer alone leaves the window as it is
    bool display = moved || s.display_mode != g_display.display_mode || s.width != g_display.width || s.height != g_display.height;
    s.display_mode = g_display.display_mode;
    if (moved || !s.monitor.empty()) s.monitor = g_display.monitor;
    s.width = g_display.width;
    s.height = g_display.height;
    s.renderer = g_display.renderer;  // the next frame shown finds it
    g_display_held = false;
    Changed(display);
}

// the action's key and its alternate as their boxes show them, the alternate blank when there is none
std::vector<std::string> KeyBoxes(size_t action) {
    std::string keys = game::Binding(action);
    size_t comma = keys.find(',');
    std::string second;
    if (comma != std::string::npos) second = keys.substr(comma + 1);
    second = second.substr(0, second.find(','));
    if (!second.empty()) second = KeyText(second);
    return {KeyText(keys.substr(0, comma)), second};
}

constexpr float kKeyBoxEms = 10.0f;  // a key box's width when the row has two

// label left, a box per key right (the key and its alternate side by side), ending where the other rows' values do;
// Enter or click starts a box's capture, right click or Delete sets `cleared`; returns the box, -1 for none
int BindRow(const char* label, const std::vector<std::string>& keys, int capturing, int& cleared) {
    const ImGuiStyle& style = ImGui::GetStyle();
    RowBox row = MeasureRow();
    float value_end = row.row_x + row.row_w - row.block_w + row.row_h + style.ItemSpacing.x + row.value_w;
    int n = int(keys.size());
    int pressed = -1;
    float box_w = n > 1 ? row.em * kKeyBoxEms : row.value_w;
    ImGui::PushID(label);
    RowLabel(row, label);
    for (int i = 0; i < n; i++) {
        float x = value_end - float(n - i) * box_w - float(n - 1 - i) * style.ItemSpacing.x;
        ImGui::SetCursorPos(ImVec2(x, row.row_y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##key", ImVec2(box_w, row.row_h))) pressed = i;
        bool deleted = ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete, false);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) || deleted) cleared = i;
        bool pointed = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        if (pointed && !keys[i].empty() && keys[i] != kUnbound) g_hovered_box = i;
        bool lit = capturing == i || ImGui::IsItemFocused() || ImGui::IsItemHovered();
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                  ImGui::GetColorU32(lit ? ImGuiCol_Header : ImGuiCol_FrameBg));
        std::string value = capturing == i ? "PRESS A KEY" : keys[i];
        float pad = (box_w - ImGui::CalcTextSize(value.c_str()).x) * 0.5f;
        ImGui::SetCursorPos(ImVec2(x + std::max(pad, 0.0f), row.row_y));
        ImGui::AlignTextToFramePadding();
        if (capturing == i) ImGui::PushStyleColor(ImGuiCol_Text, kHeading);
        ImGui::TextUnformatted(value.c_str());
        if (capturing == i) ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::PopID();
    EndRow(row);
    return pressed;
}

void StartCapture(int action, int slot) {
    g_capture_slot = slot;
    g_capture = action;
    g_capture_armed = false;
}

// Escape cancels, any other bindable key or mouse button binds; true when either ended the capture
bool StepCapture() {
    if (g_capture < 0) return false;
    int vk = game::PressedKey();
    if (!g_capture_armed) {
        g_capture_armed = !vk;
        return false;
    }
    if (!vk) return false;
    if (vk != VK_ESCAPE) game::Bind(size_t(g_capture.load()), vk, g_capture_slot);
    g_capture = -1;
    return true;
}

void PollCapture() {
    if (StepCapture()) g_capture_done = ImGui::GetFrameCount();
}

// not under a bind or on the button that just bound
bool CaptureFree() { return g_capture < 0 && ImGui::GetFrameCount() > g_capture_done + 1; }

std::string ShownText(int id) { return RowText(id, 0, g_display_held && DisplayRow(id) ? g_display : Get()); }

// HDR output needs Windows to have HDR on for the monitor the game is on
bool WaitsForHdr(int id) { return id == kHdrOutput && Get().hdr_output && !gpu::HdrOn(); }

void StepRow(int id, int step) {
    if (DisplayRow(id)) HoldDisplay(id, step);
    else RowText(id, step);
}

void ValueRow(const Row& r) {
    std::string text = ShownText(r.id) + (WaitsForHdr(r.id) ? " (HDR IS OFF IN WINDOWS)" : "");
    int step = OptionRow(r.label, text.c_str());
    if (step) StepRow(r.id, step);
}

void KeyRow(const Row& r) {
    int cleared = -1;
    int box = BindRow(r.label, KeyBoxes(size_t(r.id)), g_capture == r.id ? g_capture_slot : -1, cleared);
    // a Delete that answered a capture is no clear
    if (cleared >= 0 && CaptureFree()) game::Bind(size_t(r.id), 0, cleared);
    if (box >= 0 && CaptureFree()) StartCapture(r.id, box);
}

void DrawRows(int page) {
    for (const Row& r : PageRows(page)) {
        if (r.kind == Kind::Heading) Section(r.label);
        else if (r.kind == Kind::Value) ValueRow(r);
        else KeyRow(r);
    }
}

void Defaults(int page) {
    g_capture = -1;
    if (page == kVideoPage) g_display_held = false;
    RestoreDefaults(page);
}

// one tab a page, as wide as they share the line; LB / RB step them
void DrawTabs() {
    int step = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) - ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false);
    // a selection made here shows from the next frame, the tab drawn this one still reads as selected
    bool stepped = step && CaptureFree();
    int pages = int(std::size(kPages));
    if (stepped) g_page = StepIndex(g_page, step, pages);
    ImGui::PushStyleColor(ImGuiCol_Tab, kTab);
    ImGui::PushStyleColor(ImGuiCol_TabHovered, kTabHovered);
    ImGui::PushStyleColor(ImGuiCol_TabSelected, kHighlight);
    ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, kHeading);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 0.0f);
    if (ImGui::BeginTabBar("##pages")) {
        float gaps = ImGui::GetStyle().ItemInnerSpacing.x * float(pages - 1);
        float w = (ImGui::GetContentRegionAvail().x - gaps) / float(pages);
        for (int i = 0; i < pages; i++) {
            ImGui::SetNextItemWidth(w);
            std::string tab = std::string(kPages[i]) + "###" + kPages[i];
            if (ImGui::BeginTabItem(tab.c_str(), nullptr, stepped && i == g_page ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (!stepped && i != g_page) {
                    g_page = i;
                    g_capture = -1;
                }
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
}

void DrawTitle() {
    const char* title = "RECOMP SETTINGS";
    float title_pad = (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(title).x) * 0.5f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(title_pad, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, kHeading);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
}

// the hint line, then Back, Defaults and Apply on the right
void DrawFooter(float em) {
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    const char* hint = "F10, Escape or B closes; LB / RB change the page";
    if (g_capture >= 0) hint = "Press a key or mouse button to bind, Escape cancels";
    else if (g_page == kKeysPage && g_hovered_box >= 0) hint = "Right click or Delete clears the key";
    else if (g_display_held) hint = "Apply makes the change";
    ImGui::TextUnformatted(hint);
    ImGui::PopStyleColor();
    float bw = em * 8;
    float buttons_pad = ImGui::GetContentRegionAvail().x - bw * 3 - ImGui::GetStyle().ItemSpacing.x * 2;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(buttons_pad, 0.0f));
    if (ImGui::Button("Back", ImVec2(bw, 0))) ToggleMenu();
    ImGui::SameLine();
    if (ImGui::Button("Defaults", ImVec2(bw, 0))) Defaults(g_page);
    ImGui::SameLine();
    ImGui::BeginDisabled(!g_display_held);
    if (ImGui::Button("Apply", ImVec2(bw, 0))) Apply();
    ImGui::EndDisabled();
}

void DrawPanel() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(em * 54, em * 36), ImGuiCond_Always);
    if (g_opened.exchange(false)) ImGui::SetNextWindowFocus();
    for (const auto& [col, color] : kPanelColors) ImGui::PushStyleColor(col, color);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.6f, em * 1.2f));
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar;
    if (ImGui::Begin("##settings", nullptr, kFlags)) {
        DrawTitle();
        DrawTabs();
        float footer = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing() + em;
        ImGui::BeginChild("##rows", ImVec2(0, -footer), ImGuiChildFlags_NavFlattened);
        g_hovered_box = -1;
        DrawRows(g_page);
        ImGui::EndChild();
        DrawFooter(em);
    }
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(int(std::size(kPanelColors)));
}

// the FPS COUNTER option: top left of the window, under the panel
void DrawFpsCounter(double fps) {
    if (fps <= 0) return;  // nothing counted yet
    char text[32];
    std::snprintf(text, sizeof(text), "FPS: %.1f", fps);
    // whole multiples keep the font's pixels even
    float scale = std::max(1.0f, std::round(ImGui::GetIO().DisplaySize.y / 540.0f));
    float size = kFontPixels * scale;
    float margin = std::round(ImGui::GetIO().DisplaySize.y / 60.0f);
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    list->AddText(ImGui::GetFont(), size, ImVec2(margin + scale, margin + scale), IM_COL32(0, 0, 0, 255), text);
    list->AddText(ImGui::GetFont(), size, ImVec2(margin, margin), IM_COL32_WHITE, text);
}

// Windows asks for the cursor only when the mouse moves
void RefreshCursor() {
    HWND hwnd = static_cast<HWND>(Window());
    if (hwnd) PostMessageW(hwnd, WM_SETCURSOR, WPARAM(hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}

}  // namespace

bool MenuOpen() { return g_open.load(std::memory_order_relaxed); }

bool Capturing() { return g_capture >= 0; }

void ToggleMenu() {
    bool open = !MenuOpen();
    g_open.store(open, std::memory_order_relaxed);
    g_capture = -1;
    g_display_held = false;
    if (open) g_opened = true;
    // opening frees the cursor; closing keeps the key or button that closed the panel from the game
    game::ReleaseInput();
    RefreshCursor();
}

void DrawUi(double fps) {
    ImGuiIO& io = ImGui::GetIO();
    // ImGui sets the cursor only while the panel is open; else game_info.cpp hides it in play
    if (MenuOpen()) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.KeyRepeatRate = 0.1f;  // held arrows step ten times a second, ImGui's twenty is too fast for settings
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 720.0f);  // the font grows with the output height
    if (game::Opt().fps_counter) DrawFpsCounter(fps);
    if (!MenuOpen()) return;
    PollCapture();
    // B on a controller closes, as Escape does
    if (CaptureFree() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
        ToggleMenu();
        return;
    }
    DrawPanel();
}

void CloseGame() { PostMessageW(static_cast<HWND>(Window()), WM_CLOSE, 0, 0); }

int PanelPages() { return int(std::size(kPages)); }

const char* PanelPage(int page) { return kPages[page]; }

std::vector<PanelRow> PanelRows(int page) {
    std::vector<PanelRow> out;
    for (const Row& r : PageRows(page)) {
        PanelRow::Kind kind = PanelRow::Heading;
        if (r.kind == Kind::Bind) kind = PanelRow::Keys;
        else if (r.kind == Kind::Value) kind = ToggleFlag(Get(), r.id) ? PanelRow::Toggle : PanelRow::Value;
        // on the game's screen "this panel" is another
        bool combo = r.kind == Kind::Value && r.id == kPadCombo;
        bool name = r.kind == Kind::Value && r.id == kMonitor;
        out.push_back({kind, r.id, combo ? "BACK + START OPENS F10 PANEL" : r.label, name});
    }
    return out;
}

std::string PanelText(const PanelRow& row) {
    std::lock_guard lock(UiLock());
    return ShownText(row.id);
}

const char* PanelNote(const PanelRow& row) {
    std::lock_guard lock(UiLock());
    return row.kind == PanelRow::Toggle && WaitsForHdr(row.id) ? "HDR is off in Windows for this monitor" : "";
}

void StepPanel(const PanelRow& row, int step) {
    std::lock_guard lock(UiLock());
    StepRow(row.id, step);
}

std::vector<std::string> PanelKeys(const PanelRow& row) {
    std::string keys = game::Binding(size_t(row.id)) + ",,";
    size_t first = keys.find(','), second = keys.find(',', first + 1);
    return {keys.substr(0, first), keys.substr(first + 1, second - first - 1)};
}

void RestorePanel(int page) {
    std::lock_guard lock(UiLock());
    Defaults(page);
}

bool PanelHolds(const PanelRow& row) {
    std::lock_guard lock(UiLock());
    return row.kind == PanelRow::Value && DisplayRow(row.id) && g_display_held;
}

void ApplyPanel() {
    std::lock_guard lock(UiLock());
    if (g_display_held) Apply();
}

void DropPanel() {
    std::lock_guard lock(UiLock());
    g_display_held = false;
}

void CapturePanelKey(const PanelRow& row, int slot) {
    std::lock_guard lock(UiLock());
    StartCapture(row.id, slot);
}

void ClearPanelKey(const PanelRow& row, int slot) { game::Bind(size_t(row.id), 0, slot); }

bool PollPanelCapture() {
    std::lock_guard lock(UiLock());
    return StepCapture();
}

}  // namespace app
