#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace input {
struct Pad;
}

// the host side: window, settings
namespace app {

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: the monitor's refresh rate

// what draws the frame
enum class Renderer : uint32_t { D3D11, D3D12, Vulkan };
inline const char* RendererName(Renderer r) {
    if (r == Renderer::D3D11) return "Direct3D 11";
    return r == Renderer::Vulkan ? "Vulkan" : "Direct3D 12";
}
Renderer DefaultRenderer();  // Vulkan on Wine and Proton, Direct3D 12 where it runs, else Direct3D 11

struct Settings {
    DisplayMode display_mode = DisplayMode::Borderless;
    std::string monitor;             // the game's, by Monitor::id; empty: the primary, or where the window was taken
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    uint32_t render_percent = 100;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate
    bool vsync = true;
    bool hdr_output = true;          // HDR OUTPUT: HDR10 on a display with Windows HDR on
    uint32_t aniso = 0;              // 0 off
    Renderer renderer = DefaultRenderer();  // one that fails to start, or loses the GPU, gives way to the others
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    bool async_shaders = true;         // draws wait for new shaders off the render thread, settings file only
    uint32_t audio_output = 0;         // audio::kOutputAuto, Stereo, Surround or Mono
    std::string join_ip;                   // co-op: a host past the LAN the system link search also asks
};

Settings& Get();
void Load();
void Save();
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
void ApplyDisplay();  // any thread
struct Mode {
    uint32_t width, height;
};
struct Monitor {
    void* handle;      // HMONITOR
    std::string id;    // its device path, the same at the next start
    std::string name;  // what it calls itself, empty when it does not say
    bool primary;
};
std::vector<Monitor> Monitors();  // any thread: those the desktop is on, by Windows' numbers
void* GameMonitor();              // any thread: the setting's HMONITOR; the window's without one, or while it is missing
Mode Desktop(void* monitor);
Mode Desktop();  // the window's monitor's
Mode Output();
Mode CachedOutput();  // any thread: Output, cheap enough for every draw
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();
// any thread: the shape the frame is shown at, GameInfo::frame_aspect, else the console's 16:9 or 4:3
float FrameAspect();
uint32_t Msaa();  // samples a pixel the frame is to be drawn with, 0 for one

std::filesystem::path ExeDir();
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
void OpenGameWindowUnseen();  // the same, but not to be seen until OpenGameWindow: Windows takes its frames meanwhile
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go
inline std::atomic<uint32_t> g_pictures{0};  // whole frames with something drawn on them that were shown (src/gpu)

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// what the game repo defines once
struct Option {  // a setting in the settings file, flag or value
    const char* key;
    bool* flag;
    uint32_t* value;
};
// what the shown frame's levels, 0 to 1, go through, in this order; each leaves black and white where they are, but for
// a brightness below 1, which dims white too
struct Tone {
    float gamma = 1;       // brighter above 1, the shadows most
    float brightness = 1;  // so many times the level, less so towards white
    float contrast = 1;    // above 1 the darker half darker and the brighter half brighter
    bool operator==(const Tone&) const = default;
};
struct ScreenArea {  // pixels of the buffer
    uint32_t x = 0, y = 0, width = 0, height = 0;
};
struct GameInfo {
    const wchar_t* title;        // window and splash
    const wchar_t* short_title;  // message boxes
    const wchar_t* name;         // window classes, crash dumps, handover event
    const char* log;             // log prefix
    const char* settings;        // settings file beside the exe
    const wchar_t* splash;       // .bmp or .png beside the exe
    const wchar_t* missing;      // message when neither the game files nor a disc image are found
    std::vector<std::pair<const char*, const char*>> images;  // xbe file name, executable name
    std::vector<Option> options;
    // the settings file's toml::table, for what options cannot hold
    void (*load)(const void* table);
    void (*save)(void* table);
    void (*init)();                // after the settings load, before the window and boot
    void (*loaded)();              // image in memory, before its entry runs
    void (*window)(void* hwnd);    // the game window is up, before boot
    // window thread, each message after ImGui's; true returns result instead of the host's handling
    bool (*message)(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
    void (*ui)(double fps);        // each frame inside the ImGui frame, UiLock held
    void (*pad)(int port, input::Pad& pad);  // a polled pad before the game gets it
    void (*rumble)(int port, uint16_t& left, uint16_t& right);
    // xbe file name, SHA-1: other releases the executable runs, each from its own [xbe] named config
    std::vector<std::pair<const char*, const char*>> releases;
    float (*frame_aspect)();  // any thread: a wider shape the title draws for, null for the console's
    float (*supersample)();   // any thread: how many times the render resolution to draw at each way, null for 1
    uint32_t (*msaa)();       // render thread: Msaa(), null for 0
    Tone (*tone)();           // render thread: the shown frame's, before the title's ramp, null for none
    bool (*title_ramp)();     // render thread: false leaves the title's own gamma ramp out, null for true
    // game thread: a DrawVerticesUP or DrawIndexedVerticesUP in screen space (FVF XYZRHW: x and y the first floats of a
    // vertex) into the back buffer, width by height pixels, with the viewport there is. The vertices are a copy for the
    // draw, which the title may move. Returns how many of the areas to make black before the draw.
    uint32_t (*screen_draw)(uint8_t* vertices, uint32_t count, uint32_t stride, uint32_t width, uint32_t height,
                            const ScreenArea& view, bool textured, ScreenArea black[2]);
    bool (*frame_colour)(float m[9]);  // render thread: a 3x3 matrix on the shown frame's linear colour, false for none
    // the title's own pictures in place of textures, whatever the texture pack holds. stand_ins is a number that changes
    // with what stand_in answers, asked for once a frame. stand_in names the picture for the texture a pack knows as
    // key, 0 for the texture itself. draw_stand_in makes it: bgra holds the texture, width by height and 0xAARRGGBB,
    // and takes the picture, of any size; false draws the texture. All on the render thread, all null for none.
    uint32_t (*stand_ins)();
    uint64_t (*stand_in)(uint64_t key, uint32_t width, uint32_t height);
    bool (*draw_stand_in)(uint64_t name, uint32_t& width, uint32_t& height, std::vector<uint32_t>& bgra);
};
extern const GameInfo kGame;

// the fps cap in frames a second, the monitor's refresh rate looked up; 0 unlimited
uint32_t FpsCap();
// sleeps out the rest of the frame for the fps cap
void Pace();

}  // namespace app
