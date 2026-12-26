// the settings file beside the exe
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "audio/audio.h"
#include "core/log.h"
#include "gpu/backend.h"

namespace app {

namespace {

const char* kModes[] = {"fullscreen", "borderless", "windowed"};
// by Renderer
const char* kRenderers[] = {"d3d11", "d3d12", "vulkan"};

// settings files before the renderer key had direct3d = 11 or 12
Renderer ParseRenderer(const toml::table& t, Renderer fallback) {
    std::string name = t["renderer"].value_or(std::string());
    for (uint32_t i = 0; i < std::size(kRenderers); i++) {
        if (name == kRenderers[i]) return Renderer(i);
    }
    if (auto old = t["direct3d"].value<int64_t>()) return *old == 11 ? Renderer::D3D11 : Renderer::D3D12;
    return fallback;
}

std::filesystem::path File() { return ExeDir() / kGame.settings; }

}  // namespace

// Wine and Proton run Vulkan natively and Direct3D through a translation layer
Renderer DefaultRenderer() {
    if (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) return Renderer::Vulkan;
    return gpu::D3D12Supported() ? Renderer::D3D12 : Renderer::D3D11;
}

Settings& Get() {
    static Settings s;
    return s;
}

void Load() {
    Settings& s = Get();
    toml::table t;
    try {
        t = toml::parse_file(File().string());
    } catch (...) {
        return;
    }
    std::string mode = t["display_mode"].value_or(std::string(kModes[uint32_t(s.display_mode)]));
    for (uint32_t i = 0; i < 3; i++)
        if (mode == kModes[i]) s.display_mode = DisplayMode(i);
    s.monitor = t["monitor"].value_or(s.monitor);
    s.width = t["width"].value_or(s.width);
    s.height = t["height"].value_or(s.height);
    s.render_percent = t["render_percent"].value_or(s.render_percent);
    s.fps_cap = t["fps_cap"].value_or(s.fps_cap);
    s.vsync = t["vsync"].value_or(s.vsync);
    s.hdr_output = t["hdr_output"].value_or(s.hdr_output);
    s.aniso = t["anisotropic_filtering"].value_or(s.aniso);
    s.renderer = ParseRenderer(t, s.renderer);
    s.custom_textures = t["custom_textures"].value_or(s.custom_textures);
    s.dump_textures = t["dump_textures"].value_or(s.dump_textures);
    s.texture_dump_format = std::min(t["texture_dump_format"].value_or(s.texture_dump_format), 1u);
    s.async_shaders = t["async_shaders"].value_or(s.async_shaders);
    s.join_ip = t["join_ip"].value_or(s.join_ip);
    s.audio_output = std::min(t["audio_output"].value_or(s.audio_output), audio::kOutputMono);
    for (const Option& o : kGame.options) {
        if (o.flag) *o.flag = t[o.key].value_or(*o.flag);
        else *o.value = t[o.key].value_or(*o.value);
    }
    if (kGame.load) kGame.load(&t);
    audio::SetOutputMode(s.audio_output);
}

namespace {

toml::table Table() {
    const Settings& s = Get();
    toml::table t{{"display_mode", kModes[uint32_t(s.display_mode)]},
                  {"monitor", s.monitor},
                  {"width", int64_t(s.width)},
                  {"height", int64_t(s.height)},
                  {"render_percent", int64_t(s.render_percent)},
                  {"fps_cap", int64_t(s.fps_cap)},
                  {"vsync", s.vsync},
                  {"hdr_output", s.hdr_output},
                  {"anisotropic_filtering", int64_t(s.aniso)},
                  {"renderer", kRenderers[uint32_t(s.renderer)]},
                  {"custom_textures", s.custom_textures},
                  {"dump_textures", s.dump_textures},
                  {"texture_dump_format", int64_t(s.texture_dump_format)},
                  {"async_shaders", s.async_shaders},
                  {"join_ip", s.join_ip},
                  {"audio_output", int64_t(s.audio_output)}};
    // a game option under a runtime key is the one kept
    for (const Option& o : kGame.options) {
        if (o.flag) t.insert_or_assign(o.key, *o.flag);
        else t.insert_or_assign(o.key, int64_t(*o.value));
    }
    if (kGame.save) kGame.save(&t);
    return t;
}

}  // namespace

// written beside the real file and renamed over it, so a crash mid save keeps the old settings
void Save() {
    std::filesystem::path tmp = File();
    tmp += ".tmp";
    std::ofstream f(tmp);
    f << Table() << "\n";
    f.close();
    if (f) MoveFileExW(tmp.c_str(), File().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void LogSettings() {
    std::ostringstream text;
    text << Table();
    std::istringstream lines(text.str());
    LOGR("Settings:");
    for (std::string line; std::getline(lines, line);)
        if (!line.empty()) LOGR("  %s", line.c_str());
}

namespace {

std::string Utf8(const wchar_t* text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string out(size_t(std::max(n, 1)), 0);
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), n, nullptr, nullptr);
    out.pop_back();
    return out;
}

// the device path and the name of the monitor on each GDI device, the first of those that show the same
struct MonitorName {
    std::wstring device;
    std::string id, name;
};
std::vector<MonitorName> MonitorNames() {
    std::vector<MonitorName> out;
    UINT32 path_count = 0, mode_count = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS) return out;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(path_count);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(mode_count);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(), &mode_count, modes.data(), nullptr) !=
        ERROR_SUCCESS) {
        return out;
    }
    for (UINT32 i = 0; i < path_count; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), paths[i].sourceInfo.adapterId,
                         paths[i].sourceInfo.id};
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), paths[i].targetInfo.adapterId,
                         paths[i].targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS) continue;
        if (DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) continue;
        out.push_back({source.viewGdiDeviceName, Utf8(target.monitorDevicePath), Utf8(target.monitorFriendlyDeviceName)});
    }
    return out;
}

std::vector<Monitor> FindMonitors() {
    struct Found {
        std::wstring device;
        Monitor monitor;
    };
    std::vector<Found> found;
    auto add = [](HMONITOR mon, HDC, LPRECT, LPARAM to) -> BOOL {
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            bool primary = mi.dwFlags & MONITORINFOF_PRIMARY;
            // without a path, as on Wine, the GDI device's name has to do
            reinterpret_cast<std::vector<Found>*>(to)->push_back({mi.szDevice, {mon, Utf8(mi.szDevice), "", primary}});
        }
        return TRUE;
    };
    EnumDisplayMonitors(nullptr, nullptr, add, reinterpret_cast<LPARAM>(&found));
    // \\.\DISPLAY2 before \\.\DISPLAY10
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
        return a.device.size() != b.device.size() ? a.device.size() < b.device.size() : a.device < b.device;
    });
    std::vector<MonitorName> names = MonitorNames();
    std::vector<Monitor> out;
    for (Found& f : found) {
        auto it = std::find_if(names.begin(), names.end(), [&](const MonitorName& n) { return n.device == f.device; });
        if (it != names.end()) {
            if (!it->id.empty()) f.monitor.id = it->id;
            f.monitor.name = it->name;
        }
        out.push_back(std::move(f.monitor));
    }
    return out;
}

HMONITOR WindowMonitor() { return MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY); }

}  // namespace

// looked up again each second: the settings panel asks every frame
std::vector<Monitor> Monitors() {
    static std::mutex lock;
    static std::vector<Monitor> all;
    static ULONGLONG next = 0;
    std::lock_guard<std::mutex> guard(lock);
    if (ULONGLONG now = GetTickCount64(); now >= next) {
        all = FindMonitors();
        next = now + 1000;
    }
    return all;
}

void* GameMonitor() {
    std::string id;
    {
        std::lock_guard<std::recursive_mutex> guard(UiLock());
        id = Get().monitor;
    }
    if (!id.empty())
        for (const Monitor& m : Monitors())
            if (m.id == id) return m.handle;
    return WindowMonitor();
}

Mode Desktop() { return Desktop(WindowMonitor()); }

Mode Desktop(void* monitor) {
    HMONITOR mon = static_cast<HMONITOR>(monitor);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (GetMonitorInfoW(mon, &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_REGISTRY_SETTINGS, &dm))
        return {dm.dmPelsWidth, dm.dmPelsHeight};
    return {uint32_t(GetSystemMetrics(SM_CXSCREEN)), uint32_t(GetSystemMetrics(SM_CYSCREEN))};
}

Mode Output() {
    const Settings& s = Get();
    if (s.width && s.height) return {s.width, s.height};
    return Desktop();
}

// Output for every frame: the desktop mode lookup reads the registry, so it runs again only when the resolution
// setting or the window's monitor changes
Mode CachedOutput() {
    struct Key {
        uint32_t width;
        uint32_t height;
        HMONITOR monitor;
        bool operator==(const Key&) const = default;
    };
    static std::mutex lock;
    static Key key{};
    static Mode mode{};
    const Settings& s = Get();
    Key now{s.width, s.height, WindowMonitor()};
    std::lock_guard<std::mutex> guard(lock);
    if (!(now == key) || !mode.height) {
        key = now;
        mode = Output();
    }
    return mode;
}

// asked per frame and per HUD quad: CachedOutput costs a monitor lookup, the registry only on a change
bool Widescreen() {
    Mode m = CachedOutput();
    return m.width * 2 >= m.height * 3;  // 3:2 or wider
}

float FrameAspect() {
    if (kGame.frame_aspect) return kGame.frame_aspect();
    return Widescreen() ? 16.0f / 9.0f : 4.0f / 3.0f;
}

uint32_t Msaa() { return kGame.msaa ? kGame.msaa() : 0; }

// the frame as shown, its height and, for a title drawing a 4:3 frame shown wider, its width in pixels too
float RenderScale(uint32_t guest_height) {
    Mode out = CachedOutput();
    float aspect = FrameAspect();
    float shown = std::min(float(out.height), out.width / aspect);
    float h = shown * std::max(aspect * 0.75f, 1.0f) * (Get().render_percent / 100.0f);
    if (!guest_height) return 1.0f;
    float scale = std::max(h / guest_height, 0.1f);
    // supersampling stops at 16 times the console's size, 10240x7680 from 640x480: a texture's limit is 16384
    constexpr float kMostSupersampled = 16;
    float times = kGame.supersample ? kGame.supersample() : 1.0f;
    return times > 1 ? std::max(scale, std::min(scale * times, kMostSupersampled)) : scale;
}

}  // namespace app
