// [CHOSEN, not recovered] Modern menu: the border between the engine and the RmlUi layer.
//
// The engine side (ModernMenuBridge.cpp) is C++14 and knows the game. The UI side
// (ModernMenuUi.cpp, ModernMenuRenderer.cpp) is C++17 (RmlUi needs it) and knows only this header.
// Keep engine types out of this file.
#ifndef MENU_MODERN_UI_H
#define MENU_MODERN_UI_H

#include <string>
#include <vector>

namespace modernmenu {

struct SinglePlayerEntry
{
    int         index;
    std::string title;
};

// What the pages can ask of the game. Implemented by the engine side.
class Backend
{
public:
    virtual ~Backend() {}

    // Actions (all of them are queued as menu events, nothing runs inside a UI callback).
    virtual void quit() = 0;
    virtual void resumeGame() = 0;
    virtual void leaveGame() = 0;
    virtual void joinServer(const std::string& address, int port) = 0;
    virtual void startSinglePlayer(int index) = 0;
    virtual void useClassicMenu() = 0;

    // Data.
    virtual bool isGameRunning() = 0;
    virtual std::string playerName() = 0;
    virtual std::vector<SinglePlayerEntry> singlePlayerLevels() = 0;
    virtual bool popMessage(std::string& out) = 0;
    virtual float loadingProgress() = 0;               // 0..1
    virtual std::string loadingFile() = 0;
    virtual std::string serverName() = 0;

    virtual void log(const std::string& line) = 0;
};

enum class Page { MainMenu, Loading };

class Ui
{
public:
    // pageDirectory holds mainmenu.rml, loading.rml and their style sheets.
    // Returns null when RmlUi, the fonts or the device cannot be set up (the reason is logged).
    static Ui* create(Backend& backend, void* d3dDevice, const std::string& pageDirectory);
    virtual ~Ui() {}

    // Draws one page into the current D3D9 scene. Returns false when the page cannot be shown;
    // the caller then draws the classic menu.
    virtual bool draw(Page page, void* d3dDevice) = 0;

    // Mouse positions are in window client coordinates.
    virtual void mouseMove(int x, int y) = 0;
    virtual void mouseButton(bool down) = 0;
    virtual void character(unsigned char c, bool control, bool shift) = 0;

    // Reloads the pages from disk on the next draw.
    virtual void reload() = 0;
};

} // namespace modernmenu

#endif
