#pragma once
#include <string>
#include <vector>

#include "app/app.h"

// the settings panel on F10, or Back + Start on a controller, drawn by DrawUi (GameInfo::ui)
namespace app {

bool MenuOpen();
bool Capturing();  // a key binding waits for a key
void ToggleMenu();  // any thread
void DrawUi(double fps);
void CloseGame();  // any thread: as the window's X does

// The panel's rows for the game's own screen of them (src/game/recomp_menu.cpp), any thread. The panel and the screen
// share the key being bound and the display change that waits for Apply.
struct PanelRow {
    enum Kind { Heading, Toggle, Value, Keys } kind;
    int id;
    const char* label;
    bool name;  // its value is a name, written as it is
};
int PanelPages();
const char* PanelPage(int page);
std::vector<PanelRow> PanelRows(int page);
std::string PanelText(const PanelRow& row);  // a value; ON or OFF of a toggle
const char* PanelNote(const PanelRow& row);  // why it has no effect now, empty when it has
void StepPanel(const PanelRow& row, int step);
std::vector<std::string> PanelKeys(const PanelRow& row);  // a key row's two, empty for none
void RestorePanel(int page);
// a display change waits: its rows' values, what applies it and what drops it
bool PanelHolds(const PanelRow& row);
void ApplyPanel();
void DropPanel();
// binds the next key or mouse button pressed; PollPanelCapture each frame while Capturing, true when it ended
void CapturePanelKey(const PanelRow& row, int slot);
void ClearPanelKey(const PanelRow& row, int slot);
bool PollPanelCapture();

}  // namespace app
