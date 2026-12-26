# Medal of Honor: Frontline - XBE Recomp

An unofficial native PC port of the original Xbox version of Medal of Honor: Frontline (USA).

This port was created using the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Status

Early. The menus and the start of the first level run with the Direct3D 12 renderer and audio, with a controller or
with keyboard and mouse. Everything past that, and multiplayer, is untested.

| | |
|---|---|
| Release | Medal of Honor: Frontline (USA), title `4541001A` |
| default.xbe SHA-1 | `41c0a70f18ad48b39865df4b9854f773ad950ee2` |
| XDK | 4928 (all libraries) |
| Recompiled | 7218 functions, 197 jump tables |

## Installation

- Put your game in the `assets` folder: the disc image (`.iso`, a whole disc dump or the game partition), or the extracted data files.
- Run `MOHFL.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings can be adjusted in `settings.toml` beside the exe.

## Features

### Keyboard and Mouse
The mouse turns the view directly, not through the stick: no acceleration and no dead zone, and slower in proportion
when the view is zoomed in. Keys follow the game's own actions, so they mean the same in each of its controller
configurations; an action the chosen one leaves out (Classic MOH has no previous weapon) does nothing.

| Action | Key |
|---|---|
| Move | W A S D |
| Look | Mouse |
| Fire / Aim | Left / Right mouse button |
| Reload | R |
| Melee attack | V, Middle mouse button |
| Next / Previous weapon | Wheel down, Q / Wheel up, Z |
| Jump | Space |
| Crouch | Ctrl, C |
| Action | E |
| Center view | Home |
| Call HQ | Tab |
| Sniper zoom | Up, Down |
| HUD on / off | H |
| Pause and resume | Escape |
| Menus | Mouse, or arrows, Enter or E to select, Escape to go back |
| Close the game | Escape on the main menu |
| Settings panel | F10 |

Escape on the main menu (B on a controller, or the right mouse button) asks "Exit game?", with YES and NO as the pause
screen asks before it leaves a mission. YES closes the game, NO or Escape goes back to the menu.

### Mouse in the Menus
Moving the mouse brings Windows' arrow up over the game's menus, the mission log, the saved games and the pause screen.
What it points at becomes the selected item, as if the arrows had gone there, and the left button chooses it: the things
on the main menu's desk, a mission and its levels, the letters of the typing machine, YES and NO. The right button goes
back, the wheel steps through a list, and the captions beside the button pictures (SELECT, GO BACK, the arrows) can be
clicked. On the journal's pages a click anywhere turns the page, and it ends a movie. A key or a controller hides the
arrow until the mouse moves again. The multiplayer menus know only the captions, the wheel and the right button.

MOUSE IN MENUS on the settings panel (`mouse_in_menus` in `settings.toml`) turns it off.

### Button Prompts
With the keyboard and mouse in use, the game shows their keys in place of the Xbox buttons: a picture of the key or
of the mouse's button in the menus, on the pause screen and on the journal's pages, and its name in the messages of a
mission ("Press ESC to View Objectives", "Press E to Open Door"). They are the keys set on the KEYS page, the first
one of each action, and change with them at once. The controller's own screens keep the picture of the controller.

BUTTON PROMPTS on the settings panel (`button_prompts` in `settings.toml`) says which are shown: `auto` (the default),
those of the device used last; `keyboard`; or `controller`, the game's own. The pictures are drawn by the port
(`src/common/prompts.cpp`) to the size of the window and stand in for the game's images as a texture pack's would.

### Aspect Ratio
The picture is shown 4:3, 16:9 (the default) or 21:9, whatever the window's shape: the rest of the window is black. On an
ultrawide monitor 21:9 fills the screen, be it 2560x1080 or 3440x1440. It is chosen on the settings panel's VIDEO page,
or as `aspect_ratio` in `settings.toml`. The game itself only knows 4:3; at 16:9 and 21:9:
- the 3D view sees wider, with the same height of view, and is rendered as many pixels wide as it is shown; what the
  game leaves out of view (culling) widens with it, so nothing at the sides goes missing;
- the HUD is not stretched: the compass keeps to the left side, the weapon and ammunition to the right, the rest
  stays in the middle; fades, the pause screen's shade and the black around the sniper scope still cover the whole
  screen;
- menus, movies and loading screens stay 4:3 in the middle (the two FILL choices below stretch them), with the sides made black: the game never clears the screen
  for them, and what was there before (the menu itself, before the ratio was changed) stayed in view.

16:9 FILL and 21:9 FILL (`'16:9 fill'` and `'21:9 fill'` in the file) are the same ratios with the menus, movies and
loading screens stretched: over the whole picture at 16:9, and up to a 16:9 picture in the middle at 21:9, with what is
left at the sides black. In a mission they change nothing: the HUD and the pause screen are not stretched.

The game also leaves a margin around what it draws over the picture, for the edges a TV did not show. It put a black
border around the menus, so at any shape they and the loading screens are drawn without it, up to the edges of the picture. In a mission the
HUD and the pause screen keep it, and stay where the game puts them.

### Field of View
FIELD OF VIEW on the settings panel's VIDEO page (`field_of_view` in `settings.toml`, in degrees across the picture; 0 for
the default) sets how wide the view of the world is, from 70 to 120 in steps of 1. The game's own, marked DEFAULT, is 70 at
4:3, 86 at 16:9 and 102 at 21:9; less than it brings everything nearer. The weapon in hand keeps its size, aiming still zooms, and a sniper scope brings things as near as before.
The game's scripted scenes keep their own view.

### Double Draw Distance
Each level has a distance past which nothing is drawn, 95 to 350 in the game's units, and a fog that hides where it ends.
With DOUBLE DRAW DISTANCE (the VIDEO page, or `double_draw_distance` in `settings.toml`; off by default) both lie twice as
far: at night in the port of Lorient, chimneys and cranes come out of what was fog. The landing on D-Day is left as it is,
since all of it is drawn already and its fog covers ships that are plain shapes without a texture.

### Frame Rates Above 60
The game never draws more than 60 frames a second: it waits for the console's 60 Hz video signal and moves by whole
sixtieths of a second. With MAX FRAME RATE on the settings panel's VIDEO page (`fps_cap` in `settings.toml`; 60 by
default) above 60, REFRESH RATE on a faster monitor or UNLIMITED, it draws as many as that and moves by the time that
went by. It can be changed while playing; at 60 and below the game keeps its own timing.

What the game does by the frame is corrected (`src/game/frame_rate.cpp`), so that it is what it is at 60:
- menus, fades, the HUD and the mission's clock, which would stand still;
- the clock of the mission's scripts, which would run up to about one percent fast or slow later in a mission;
- the way of vehicles and boats, which would take their turns too sharply;
- soldiers' faces and heads, and how much their aim strays when the player moves: they would hit more often;
- the rate of fire of all weapons, the view's kick, the height of a jump, steering in the air, sliding on steep slopes,
  ladders, the shaking of the view and the compass.

A thrown grenade still lands up to about 15 cm from where it does at 60.

### FPS Counter
FPS COUNTER on the VIDEO page (`fps_counter` in `settings.toml`; off by default) shows the frames a second in the top left
corner of the window, over the last half second. It counts the frames that reach the monitor.

### Renderer
RENDERER on the settings panel's VIDEO page picks DIRECTX 12 (the default), DIRECTX 11 or VULKAN, or `renderer` in
`settings.toml`: `d3d12`, `d3d11` or `vulkan`. One the computer does not support is left out. Apply changes it in about a
second, also in the middle of a mission. The three draw the same picture, with the same options.

Shaders the game has not needed before are made in the background: rather than stop until one is ready, the game keeps the
last picture up for 0.2 seconds at most, after which what still waits for a shader appears a moment late.
`async_shaders = false` in `settings.toml` waits for each.

### Monitor
MONITOR, on the same page, picks the display the game is shown on, by its number and name; Apply moves the window there.
RESOLUTION lists that monitor's sizes, and one it does not have goes back to its own. The choice is kept as `monitor` in
`settings.toml`; with none, or while that monitor is not connected, the game opens on the main one.

### Gamma, Brightness and Contrast
Three options on the settings panel's VIDEO page, each from 0.50 to 2.00 with 1.00, the default, for the game's own
picture, or `gamma`, `brightness` and `contrast` in `settings.toml` in percent:
- GAMMA above 1.00 lifts the shadows most and leaves black and white where they are;
- BRIGHTNESS above 1.00 brightens everything by as much, less so what is already bright, so that dark places stay dark
  beside bright ones and paper and sky do not turn plain white; below 1.00 it dims the whole picture;
- CONTRAST above 1.00 makes the dark half darker and the bright half brighter; below 1.00 they come closer.

They work with every renderer, on menus and movies too, and leave the panel alone. They are applied before the game's own
curve, below, so that shadows it would turn black come back.

### Xbox Contrast
The Xbox game is dark by design: in play and in its menus it sets a contrast curve on the console's video output that
about halves the shadows (level 16 of 255 becomes 7, 32 becomes 16) and lifts the highlights a little. The port shows it
as the console did; XBOX CONTRAST, under CONTRAST (or `xbox_contrast` in `settings.toml`; on by default), leaves the curve
out when off. Loading screens have no such curve and stay as they are. It goes together with the three above.

### HDR Output
On a monitor with HDR on in Windows, HDR OUTPUT (the VIDEO page, or `hdr_output` in `settings.toml`; on by default) stretches
the brightest parts of the picture up to what the monitor can show; off, the game looks as it does without HDR. While
Windows has HDR off for the monitor the game is on the option does nothing, and says so.

### Colorblind Mode
COLORBLIND MODE on the VIDEO page (`colorblind_mode` in `settings.toml`: `off`, the default, `protanopia`, `deuteranopia`
or `tritanopia`) changes the colors that such eyes take for one another so that they can be told apart: with the first two
the red in a color shows as blue as well, with the third blues become bluer and yellows yellower. Greys, white and black
stay. It covers the whole picture, the HUD, menus and movies included. What is lost to such an eye is computed from the
matrices of [Machado, Oliveira and Fernandes (2009)](https://www.inf.ufrgs.br/~oliveira/pubs_files/CVD_Simulation/CVD_Simulation.html).

### Anti-Aliasing
Smooths the jagged edges. ANTI-ALIASING is on the settings panel's VIDEO page, or `anti_aliasing` in `settings.toml`:
- `off` (the default): the game's own picture;
- `fxaa`: a light filter over the finished 3D view, before the HUD is drawn, so text and the crosshair stay sharp;
- `msaa 2x`, `msaa 4x` or `msaa 8x`: the edges of walls, soldiers and weapons are drawn with 2, 4 or 8 samples a pixel.
  Textures stay as sharp as they are, and so do the edges inside them: leaves and fences are not smoothed. A graphics
  card without as many samples uses the most it has;
- `ssaa`: the frame is drawn twice as wide and as high as the render resolution says, then reduced. The best picture,
  leaves and fences included, for four times the pixels. It has `fxaa` over the large frame as well.

### Ambient Occlusion
Darkens softly where surfaces meet and light would hardly reach: corners, window frames, under kerbs and at the feet of
soldiers. AMBIENT OCCLUSION is on the same page, or `ambient_occlusion`: `off` (the default), `low` (half the resolution,
fewer samples) or `high`, shown as (GTAO) LOW and (GTAO) HIGH after the method, ground truth ambient occlusion. It leaves
the weapon in hand, the HUD, the sky, smoke and glass alone and fades with the game's fog.

### Quick Tap Fire
In the game, a press of fire soon after letting go does nothing for a while: about half a second with the automatic
weapons, so an MP-40 tapped fires about twice a second where held it fires ten times. With QUICK TAP FIRE (the
settings panel's MOUSE & CONTROLLER page, or `quick_tap_fire` in `settings.toml`; off by default) a press fires if the
weapon is ready, by the weapon's own rate of fire: a tap never fires sooner than holding fire would, and one that comes
too soon and is let go does nothing, neither a shot nor its kick. It works the same with a mouse button or a controller's
trigger. Weapons that were not held back (the Colt, the sniper rifles, grenades) are unchanged.

### Aim Down Sights
In the game, aiming zooms the view and the weapon stays at the hip, but for the two sniper rifles and their scope. With
AIM DOWN SIGHTS (the MOUSE & CONTROLLER page, or `aim_down_sights` in `settings.toml`; off by default) aiming brings the
weapon's own sights to the middle of the screen and hides the crosshair. For a reload or a change of weapons it goes back
to the hip, and comes up again if aim is still held. The zoom, the accuracy and the recoil are the game's own. It covers
the Colt .45, Walther P38, silenced pistol, M1 Garand, Thompson, MP-40, StG 44, BAR and shotgun; the Panzerschreck and
the grenades do not aim in the game, and the sniper rifles keep their scope.

### Walk While Aiming
Aiming stops the player in the game: the keys or the stick that move sideways lean instead, back lowers the player, and
forward raises a crouched one. With WALK WHILE AIMING (on the same page, or `walk_while_aiming`; off by default) they
walk, at 60% of the usual speed, and only the crouch key crouches. It works with or without AIM DOWN SIGHTS, and with the
sniper rifles.

### Controller
Supports Xbox, PlayStation and Switch controllers, with hot plugging and rumble. It works beside the keyboard and mouse.

### Settings Panel
F10, or Back + Start on a controller, opens it over the game: mouse sensitivity and Y axis, the mouse in the menus, every
key with an alternate, the button prompts, quick tap fire, aim down sights, walking while aiming, the display settings, the monitor, the
aspect ratio, the field of view, the FPS counter, HDR output, the renderer, the draw distance, gamma, brightness, contrast, the Xbox contrast, the
colorblind mode, anti-aliasing and ambient occlusion. They are kept in `settings.toml`. MOUSE SENSITIVITY goes from 0.1 to 5.0; the file has it in percent (`mouse_sensitivity = 100` is 1.0).

The same settings are on the game's own Options screen: the sheets of paper pinned to the wall beside the sign light up as
"Recomp Settings" and open them as a list on paper, like the Bonus list, for the keyboard, the mouse and a controller.
Up from the first line goes to the pages' names, where left and right change the page; the X button (R) restores the
page's defaults when pressed twice, and on the KEYS page Y (Space) clears a key.

![Opening Recomp Settings from the game's Options screen and going through its three pages](docs/recomp-settings.gif)

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
- **GPU** with support for Direct3D 12, Direct3D 11 or Vulkan 1.3

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Put the game's disc image (`.iso`) in the `assets` folder. `build.bat` copies `default.xbe` out of it, which is the
file the build recompiles; the game's data is read from the disc image at run time. The extracted data files also work,
with `default.xbe` and the game's folders beside it.

### 3. Install Dependencies
Install Visual Studio 2022 (or its Build Tools) with **Desktop development with C++**, **C++ Clang tools for Windows**
and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a few minutes. The exe is written to `out\build\release`.

### Testing with scripted input
With the environment variable `MOHFL_SCRIPT` set to a text file, the game takes its keys and mouse from that file in place
of the real ones, following it as lines are added, and logs the player's view and speed and the controller layout in
`logs/mohfl.log`, with each kind of 2D draw and where the aspect ratio put it. Lines are `tap <key> [ms]`, `down <key>`, `up <key>`, `mouse <dx> <dy> [ms]`, `cursor <x> <y>` (the
arrow in the menus, in the window's pixels), `wheel <notches>` and `wait <ms>`.

## SDK

CMake downloads the SDK on the first build, the version `XBE_SDK_COMMIT` in `CMakeLists.txt` names; an `sdk/` folder in
the repository is used in its place. Files of that version this port changes are in `src/app`, `src/gpu` and `src/d3d`,
which are built in place of the SDK's own, so another version needs them brought over first.

Three things come from a newer version, `909742f`:
- **Sound** - `src/audio` and `src/xdk` are that version's files as they are, with its reverb, resampling and levels.
  `src/xdk/newer_names.h` and `src/gpu/capture.h` give them the few names the pinned version lacks, and
  `config/xdk/4928/layout.toml` has two more values for them, `Centre_Share` and `Listener_SideLate`, taken from that
  version's own XDK 4928 and not proven in this game.
- **MSAA** - in the three renderers of `src/gpu`; the samples come from `GameInfo::msaa`, and the passes inside the frame
  read the depth and the colour of a frame with several samples through a copy with one.
- **Shaders in the background** - in the three renderers and `src/gpu/shader_builds.cpp`.

The port's own changes:

- **XDK 4928** - `config/xdk/4928/layout.toml`, every other value proven at an address in this game's `default.xbe` (all
  equal 4831's), and `config/xdk/4928/signatures.toml`, signed from `config/game.toml`.
- **Disc image beside a lone xbe** - `src/app/game_files.cpp`: an xbe alone in `assets` beside a disc image
  is the build's copy, and the game runs from the disc image; the extracted files win when there is anything else.
- **2D for a wider frame** - `src/app/app.h` and `src/d3d/d3d8.cpp`: `GameInfo::screen_draw` gets a copy of
  each screen space DrawVerticesUP into the back buffer, which the title may move, and says how much of the left and right
  to make black before it.
- **DXT textures smaller than a block** - `src/gpu/texture.cpp`: a 1 or 2 texel wide or high DXT texture, which
  the backends make a whole 4x4 block, has its texels stretched over the block, as it was sampled across all of it
  (the sniper scope's black sides showed the scene through).
- **Render width** - `src/app/settings.cpp`: a 4:3 frame shown wider renders as many pixels across as it shows,
  not only as many down.
- **The output's size** - `src/app/app.h` declares `CachedOutput`, which the 21:9 picture takes its shape from.
- **Passes inside the frame** - `src/gpu/frame_fx.h` and the three renderers: a game's `FrameEffects` are told of
  the title's draws, its clears and the finished frame, and run full screen passes in between that read the frame and its
  depth, with the same shaders on every renderer (anti-aliasing and ambient occlusion, `src/common/post_fx.cpp`).
- **Supersampling** - `src/app/app.h` and `src/app/settings.cpp`: `GameInfo::supersample` multiplies the
  render resolution.
- **Reducing a larger frame** - `src/gpu/pass_hlsl.h` and `BlitFrame` of the three renderers: a frame drawn larger
  than it is shown is averaged over all the pixels each shown one covers; it took one sample, so RENDER RESOLUTION
  200% smoothed little.
- **Gamma, brightness and contrast** - `src/app/app.h` and `src/gpu/backend_common.cpp`: `GameInfo::tone`,
  applied before the title's own gamma ramp in one lookup (`FrameRamp`) that the three renderers share, and
  `GameInfo::title_ramp`, which may leave the title's out.
- **The frame rate limit for the game** - `src/app/app.h` and `src/app/main.cpp`: `app::FpsCap()`, the
  limit in frames a second, with REFRESH RATE looked up.
- **The monitor** - `src/app/app.h`, `settings.cpp` and `main.cpp`: the `monitor` setting, the monitors with their
  names (`Monitors`), and display changes made on the chosen one; a changed display mode is undone on its own monitor.
- **Broken frames on Direct3D 11** - `src/gpu/d3d11.cpp`: when the vertex buffer started over in the middle of a
  draw, what that draw had written before was thrown away and stretched shapes covered the screen for a frame, every few
  seconds. A draw's data now goes in as one piece (`ReserveRing`).
- **A build that links only the exe** - `CMakeLists.txt`: marks the DLL current, which the exe would
  otherwise take for out of date and compile again at the next start.

`config/game.toml` was written by `xbe_symbols`. Eight XDK functions its 4831 based first pass missed were found by
hand and are marked `# by hand`: `D3DDevice_BeginPush`, `D3DDevice_EndPush`, `D3DDevice_SetLight`,
`D3DDevice_LightEnable`, `D3DDevice_SetMaterial`, `D3DDevice_Release`, `D3DResource_BlockUntilNotBusy` and
`IDirectSoundBuffer_SetCurrentPosition`.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on. The files in `src/app`, `src/audio`, `src/d3d`, `src/gpu` and `src/xdk` come from it, under its MIT license (`src/SDK_LICENSE.txt`).
- The keyboard and mouse code and the settings panel come from the author's Red Dead Revolver port, made with the same tool.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.
