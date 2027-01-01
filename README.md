# Medal of Honor: Frontline - XBE Recomp

An unofficial native PC port of the original Xbox version of Medal of Honor: Frontline (USA).

This port was created using the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Status

Playable from start to finish, only multiplayer is untested.

| | |
|---|---|
| Release | Medal of Honor: Frontline (USA), title `4541001A` |
| default.xbe SHA-1 | `41c0a70f18ad48b39865df4b9854f773ad950ee2` |
| XDK | 4928 (all libraries) |
| Recompiled | 7218 functions, 197 jump tables |

## Installation

The latest version of [MOHFL-XBERecomp](https://github.com/TheStranger67/MOHFL-XBERecomp/releases) can be found in the Releases page.

- Put your game in the `assets` folder: the disc image (`.iso`, a whole disc dump or the game partition), or the extracted data files.
- Run `MOHFL.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp Settings can be adjusted in the in-game options menu while the game is running, or through the Settings overlay, which is opened with <kbd>F10</kbd> or Back + Start on a controller.

![Opening Recomp Settings from the game's Options screen and going through its three pages](docs/recomp-settings.gif)

## Features

### Display
- **Monitor** - Choose which monitor the game is displayed on.
- **Display Mode** - Switch between Fullscreen, Borderless and Windowed.
- **Resolution** - Lists every mode your monitor reports and defaults to your desktop resolution.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution.
- **Aspect Ratio** - Choose between 4:3, 16:9 and 21:9, with a wider view and an unstretched HUD. The Fill choices also stretch the menus, movies and loading screens, up to 16:9.
- **Field of View** - Sets the horizontal field of view during gameplay from 70 to 120 degrees.
- **Max Frame Rate** - Caps the frame rate from 30 to 360 or to your monitor's refresh rate, or removes the cap entirely. Above 60, the game's speed, physics and animations are corrected to stay as they are at 60.
- **Vertical Sync** - Reduces screen tearing.
- **FPS Counter** - Displays the frame rate on screen.
- **HDR Output** - Displays the game in HDR10 on monitors with Windows HDR turned on, with brighter highlights.
- **Colorblind Mode** - Adjusts the colors for protanopia, deuteranopia or tritanopia.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan, which can be switched while the game is running.
- **Double Draw Distance** - Doubles how far the levels are drawn and pushes their fog back as far.
- **Gamma, Brightness and Contrast** - Adjust the picture from 0.50 to 2.00.
- **Xbox Contrast** - Toggles the contrast curve of the Xbox version, which darkens the shadows.
- **Fast Approximate Antialiasing (FXAA)** - A light filter that smooths jagged edges and leaves the HUD sharp.
- **Multisample Antialiasing (MSAA)** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image. MSAA does not smooth alpha-tested edges such as fences and foliage.
- **Supersample Antialiasing (SSAA)** - Renders four times the pixels for the best image, fences and foliage included.
- **Ambient Occlusion** - Adds soft contact shadows where surfaces meet, using GTAO in Low or High quality.
- **Anisotropic Filtering** - Forces the selected anisotropic filtering level, up to 16x, on the game's textures.

### Input
- **Mouse and Keyboard** - Full keyboard and mouse support with raw input, adjustable sensitivity and two bindable keys for each action.
- **Walk Key** - Walks at half speed while the key is held, with quieter steps.
- **Weapon Keys** - Takes each weapon in hand with its own number key.
- **Grenade Key** - Draws a grenade at once, throws it when the key is released, and takes the weapon back.
- **Scope Zoom** - Zooms sniper scopes with the mouse wheel. Outside a scope it still changes weapons.
- **Mouse in Menus** - Adds a cursor to the game's menus, to select, go back and scroll with the mouse.
- **Button Prompts** - Shows your keys in place of the Xbox buttons in the menus and messages. Choose between Auto, Keyboard and Controller.
- **Controller** - Supports Xbox, PlayStation and Switch controllers, with hot plugging and rumble.
- **Join Order** - In split screen the first to press A or E is player 1, the next player 2 and so on, on a controller or the keyboard.

<details>
<summary>Default keys</summary>

| Action | Key |
|---|---|
| Move | W A S D |
| Walk (hold) | Shift |
| Look | Mouse |
| Fire / Aim | Left / Right mouse button |
| Reload | R |
| Melee attack | V, Middle mouse button |
| Next / Previous weapon | Wheel down, Q / Wheel up, Z |
| Weapon 1 to 8 | 1 to 8 |
| Throw a grenade (hold and release) | G |
| Jump | Space |
| Crouch | Ctrl, C |
| Action | E |
| Center view | Home |
| Call HQ | Tab |
| Sniper zoom | Mouse wheel, or Up, Down |
| HUD on / off | H |
| Pause and resume | Escape |
| Menus | Mouse, or arrows, Enter or E to select, Escape to go back |
| Close the game | Escape on the main menu |
| Settings overlay | F10 |

</details>

### Gameplay
- **M1 Garand Early Reload** - Allows reloading the M1 Garand before its clip is empty. Off by default.
- **Quick Tap Fire** - Removes the delay between taps of the trigger with automatic weapons, without exceeding their rate of fire.
- **Aim Down Sights** - Brings the weapon's own sights to the middle of the screen when aiming. Sniper rifles keep their scope.
- **Walk While Aiming** - Allows walking at a reduced speed while aiming, instead of leaning.

### Miscellaneous
- **More Sounds at Once** - Gunshots, hits and passing bullets are no longer dropped or cut short in busy fights.
- **Exit Game** - Close the game from its main menu with <kbd>Escape</kbd>, or B on a controller.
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

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on. The files in `src/app`, `src/audio`, `src/d3d`, `src/gpu` and `src/xdk` come from it, under its MIT license (`src/SDK_LICENSE.txt`).
- The keyboard and mouse code and the settings panel come from the author's Red Dead Revolver port, made with the same tool.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.
