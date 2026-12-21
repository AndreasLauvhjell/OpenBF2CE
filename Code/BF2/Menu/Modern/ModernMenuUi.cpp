// [CHOSEN, not recovered] Modern menu pages on RmlUi.
//
// Pages are plain files (.rml/.rcss) that a mod can replace. A page talks to the game with inline
// commands, for example onclick="join". The page ids that the code fills are listed in README.md.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ModernMenuUi.h"
#include "ModernMenuFonts.h"
#include "ModernMenuRenderer.h"
#include "ModernMenuVideoFile.h"
#include "../MenuViewport.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <algorithm>
#include <memory>

namespace modernmenu {
namespace {

class SystemInterface : public Rml::SystemInterface
{
public:
    explicit SystemInterface(Backend& backend) : m_backend(backend) {}

    double GetElapsedTime() override
    {
        static const ULONGLONG start = GetTickCount64();
        return static_cast<double>(GetTickCount64() - start) / 1000.0;
    }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_WARNING || type == Rml::Log::LT_ASSERT)
            m_backend.log("modern menu: " + message);
        return true;
    }
    void SetClipboardText(const Rml::String& text) override
    {
        if (!OpenClipboard(nullptr))
            return;
        EmptyClipboard();
        HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
        if (handle)
        {
            std::memcpy(GlobalLock(handle), text.c_str(), text.size() + 1);
            GlobalUnlock(handle);
            SetClipboardData(CF_TEXT, handle);
        }
        CloseClipboard();
    }
    void GetClipboardText(Rml::String& text) override
    {
        text.clear();
        if (!OpenClipboard(nullptr))
            return;
        if (HANDLE data = GetClipboardData(CF_TEXT))
            if (const char* p = static_cast<const char*>(GlobalLock(data)))
            {
                text = p;
                GlobalUnlock(data);
            }
        CloseClipboard();
    }

private:
    Backend& m_backend;
};

// The newest write time of the page files, used for live reload.
unsigned long long newestWriteTime(const std::string& directory)
{
    unsigned long long newest = 0;
    WIN32_FIND_DATAA found;
    HANDLE search = FindFirstFileA((directory + "/*.r*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return 0;
    do
    {
        const unsigned long long time =
            (static_cast<unsigned long long>(found.ftLastWriteTime.dwHighDateTime) << 32)
            | found.ftLastWriteTime.dwLowDateTime;
        if (time > newest)
            newest = time;
    }
    while (FindNextFileA(search, &found));
    FindClose(search);
    return newest;
}

// The pages of the menu, "page:/<name>". A loose file of a page folder wins, folder by folder;
// else the game's own file system answers with ModernMenu/<name>, so a client zip that is mounted
// in ClientArchives.con works. The source of each file is logged once.
class PageFiles : public Rml::FileInterface
{
public:
    PageFiles(Backend& backend, const std::vector<std::string>& dirs) : m_backend(backend), m_dirs(dirs) {}

    Rml::FileHandle Open(const Rml::String& path) override
    {
        if (path.compare(0, 6, "page:/") != 0)
            return 0;
        const std::string name = path.substr(6);
        Handle* handle = new Handle;
        for (const std::string& dir : m_dirs)
        {
            const std::string file = dir + "/" + name;
            if (GetFileAttributesA(file.c_str()) == INVALID_FILE_ATTRIBUTES)
                continue;
            if (fopen_s(&handle->file, file.c_str(), "rb") == 0 && handle->file)
            {
                logSource(name, "loose file " + file);
                return reinterpret_cast<Rml::FileHandle>(handle);
            }
        }
        if (m_backend.readGameFile("ModernMenu/" + name, handle->data))
        {
            logSource(name, "game file system, ModernMenu/" + name);
            return reinterpret_cast<Rml::FileHandle>(handle);
        }
        logSource(name, "NOT FOUND");
        delete handle;
        return 0;
    }
    void Close(Rml::FileHandle file) override
    {
        Handle* handle = reinterpret_cast<Handle*>(file);
        if (handle->file)
            fclose(handle->file);
        delete handle;
    }
    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override
    {
        Handle* handle = reinterpret_cast<Handle*>(file);
        if (handle->file)
            return fread(buffer, 1, size, handle->file);
        const size_t count = std::min(size, handle->data.size() - handle->position);
        std::memcpy(buffer, handle->data.data() + handle->position, count);
        handle->position += count;
        return count;
    }
    bool Seek(Rml::FileHandle file, long offset, int origin) override
    {
        Handle* handle = reinterpret_cast<Handle*>(file);
        if (handle->file)
            return fseek(handle->file, offset, origin) == 0;
        long base = origin == SEEK_CUR ? static_cast<long>(handle->position)
                  : origin == SEEK_END ? static_cast<long>(handle->data.size()) : 0;
        if (base + offset < 0 || base + offset > static_cast<long>(handle->data.size()))
            return false;
        handle->position = static_cast<size_t>(base + offset);
        return true;
    }
    size_t Tell(Rml::FileHandle file) override
    {
        Handle* handle = reinterpret_cast<Handle*>(file);
        return handle->file ? static_cast<size_t>(ftell(handle->file)) : handle->position;
    }

private:
    struct Handle
    {
        FILE*       file = nullptr;
        std::string data;
        size_t      position = 0;
    };

    void logSource(const std::string& name, const std::string& source)
    {
        if (m_logged.insert(name + source).second)
            m_backend.log("modern menu: page " + name + " from " + source);
    }

    Backend&                  m_backend;
    std::vector<std::string>  m_dirs;
    std::set<std::string>     m_logged;
};

unsigned long long newestWriteTime(const std::vector<std::string>& dirs)
{
    unsigned long long newest = 0;
    for (const std::string& dir : dirs)
        newest = std::max(newest, newestWriteTime(dir));
    return newest;
}

class UiImpl;

// The wheel arrives as window messages of the menu's thread; the game input does not carry it.
int   s_wheelDelta = 0;
HHOOK s_wheelHook = nullptr;

LRESULT CALLBACK wheelHook(int code, WPARAM removal, LPARAM data)
{
    const MSG* message = reinterpret_cast<const MSG*>(data);
    if (code == HC_ACTION && removal == PM_REMOVE && message->message == WM_MOUSEWHEEL)
        s_wheelDelta += GET_WHEEL_DELTA_WPARAM(message->wParam);
    return CallNextHookEx(s_wheelHook, code, removal, data);
}

class CommandListener : public Rml::EventListener
{
public:
    CommandListener(UiImpl& ui, const Rml::String& command) : m_ui(ui), m_command(command) {}
    void ProcessEvent(Rml::Event& event) override;
    void OnDetach(Rml::Element*) override { delete this; }

private:
    UiImpl&     m_ui;
    Rml::String m_command;
};

class CommandListenerInstancer : public Rml::EventListenerInstancer
{
public:
    explicit CommandListenerInstancer(UiImpl& ui) : m_ui(ui) {}
    Rml::EventListener* InstanceEventListener(const Rml::String& value, Rml::Element*) override
    {
        return new CommandListener(m_ui, value);
    }

private:
    UiImpl& m_ui;
};

// Button sounds: toggleFieldPress on hover, buttonPress on click. A button's sound="name"
// attribute replaces the click sound; sound="" makes it silent.
class SoundListener : public Rml::EventListener
{
public:
    explicit SoundListener(Backend& backend) : m_backend(backend) {}
    void ProcessEvent(Rml::Event& event) override
    {
        Rml::Element* element = event.GetTargetElement();
        while (element && element->GetTagName() != "button")
            element = element->GetParentNode();
        if (event.GetId() == Rml::EventId::Click)
        {
            if (element)
                play(element->GetAttribute<Rml::String>("sound", "buttonPress"));
            return;
        }
        if (element && element != m_hovered)
            play("toggleFieldPress");
        m_hovered = element;
    }
    void forget() { m_hovered = nullptr; }

private:
    void play(const Rml::String& name)
    {
        if (!name.empty())
            m_backend.playSound(name);
    }

    Backend&      m_backend;
    Rml::Element* m_hovered = nullptr;          // only compared, never read
};

class UiImpl : public Ui
{
public:
    UiImpl(Backend& backend, IDirect3DDevice9* device, const std::vector<std::string>& pages)
        : m_backend(backend), m_pages(pages), m_files(backend, pages), m_system(backend), m_renderer(device), m_instancer(*this),
          m_sounds(backend)
    {
    }

    ~UiImpl() override
    {
        if (m_initialised)
            Rml::Shutdown();
    }

    bool initialise()
    {
        Rml::SetSystemInterface(&m_system);
        Rml::SetFileInterface(&m_files);
        Rml::SetRenderInterface(&m_renderer);
        m_renderer.setGameFileReader([this](const std::string& path, std::string& data) {
            return m_backend.readGameFile(path, data);
        });
        if (!Rml::Initialise())
        {
            m_backend.log("modern menu: RmlUi did not start");
            return false;
        }
        m_initialised = true;
        Rml::Factory::RegisterEventListenerInstancer(&m_instancer);
        if (!loadFonts())
            return false;
        m_context = Rml::CreateContext("modernmenu", Rml::Vector2i(1280, 720));
        if (!m_context)
        {
            m_backend.log("modern menu: no RmlUi context");
            return false;
        }
        return true;
    }

    bool draw(Page page, void* d3dDevice) override
    {
        IDirect3DDevice9* device = static_cast<IDirect3DDevice9*>(d3dDevice);
        m_renderer.setDevice(device);

        IDirect3DSurface9* backBuffer = nullptr;
        if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)))
            return false;
        D3DSURFACE_DESC desc = {};
        backBuffer->GetDesc(&desc);
        backBuffer->Release();
        // The retail menu is 4:3: the pages and the movie fill a centred 4:3 rectangle.
        const auto view = dice::hfe::ui::MenuViewport::fit(desc.Width, desc.Height);
        m_screenWidth = static_cast<int>(desc.Width);
        m_screenHeight = static_cast<int>(desc.Height);
        m_x = static_cast<int>(view.x);
        m_y = static_cast<int>(view.y);
        m_width = static_cast<int>(view.width);
        m_height = static_cast<int>(view.height);

        D3DDEVICE_CREATION_PARAMETERS creation = {};
        if (SUCCEEDED(device->GetCreationParameters(&creation)))
            m_window = creation.hFocusWindow;
        if (!s_wheelHook && m_window)
            s_wheelHook = SetWindowsHookExA(WH_GETMESSAGE, wheelHook, nullptr,
                                            GetWindowThreadProcessId(m_window, nullptr));

        // A window smaller than the back buffer is scaled down at present, which drops rows of pixels
        // and cuts the tops and bottoms of letters. Say so once per size.
        RECT client = {};
        if (m_window && GetClientRect(m_window, &client) && client.bottom > 0
            && (client.bottom != m_loggedClient || m_screenHeight != m_loggedScreen))
        {
            m_loggedClient = client.bottom;
            m_loggedScreen = m_screenHeight;
            m_backend.log("modern menu: window " + std::to_string(client.right) + "x" + std::to_string(client.bottom)
                          + ", back buffer " + std::to_string(m_screenWidth) + "x" + std::to_string(m_screenHeight));
        }

        m_context->SetDimensions(Rml::Vector2i(m_width, m_height));
        // Pages are written for the 1024x768 stage of the retail menu.
        m_context->SetDensityIndependentPixelRatio(m_height / 768.0f);

        reloadIfChanged();
        if (!show(page))
            return false;
        refresh(page);
        captureIfDue();
        if (s_wheelDelta)
        {
            const float steps = -static_cast<float>(s_wheelDelta) / WHEEL_DELTA;
            s_wheelDelta = 0;
            m_context->ProcessMouseWheel(Rml::Vector2f(0.0f, steps), 0);
        }

        // A movie behind the main menu (not over a running game). The page's body gets the class
        // "video" so that its style sheet can drop the solid background.
        IDirect3DTexture9* movie = nullptr;
        VideoFrame frame;
        if (page == Page::MainMenu && !m_backend.isGameRunning())
        {
            if (m_file.width() > 0)
            {
                movie = m_file.frame(device);
                frame.width = m_file.width();
                frame.height = m_file.height();
            }
            else if (m_backend.gameVideoFrame(frame))
                movie = static_cast<IDirect3DTexture9*>(frame.texture);
        }
        m_document->SetClass("video", movie != nullptr);
        m_context->Update();

        if (!m_renderer.beginFrame(m_x, m_y, m_width, m_height, m_screenWidth, m_screenHeight,
                                   !m_backend.isGameRunning()))
            return false;
        if (movie)
            m_renderer.drawBackground(movie, frame.width, frame.height, frame.u, frame.v, m_width, m_height);
        m_context->Render();
        m_renderer.endFrame();
        return true;
    }

    void mouseMove(int x, int y) override
    {
        // The engine already converted client coordinates to viewport pixels.
        x -= m_x;
        y -= m_y;
        if (m_context)
            m_context->ProcessMouseMove(x, y, 0);
    }

    void mouseButton(bool down) override
    {
        if (!m_context)
            return;
        // The click that was captured as a binding also arrives here: drop it.
        if (down && (m_captureFrames > 0 || GetTickCount64() < m_ignoreClicksUntil))
            return;
        if (down)
            m_context->ProcessMouseButtonDown(0, 0);
        else
            m_context->ProcessMouseButtonUp(0, 0);
    }

    void character(unsigned char c, bool control, bool shift) override
    {
        if (!m_context)
            return;
        const int modifiers = (control ? Rml::Input::KM_CTRL : 0) | (shift ? Rml::Input::KM_SHIFT : 0);
        Rml::Input::KeyIdentifier key = Rml::Input::KI_UNKNOWN;
        switch (c)
        {
        case 8:    key = Rml::Input::KI_BACK; break;
        case 9:    key = Rml::Input::KI_TAB; break;
        case 10:
        case 13:   key = Rml::Input::KI_RETURN; break;
        case 0x7F: key = Rml::Input::KI_DELETE; break;
        default:
            break;
        }
        if (control)
        {
            if (c == 'v') key = Rml::Input::KI_V;
            else if (c == 'c') key = Rml::Input::KI_C;
            else if (c == 'x') key = Rml::Input::KI_X;
            else if (c == 'a') key = Rml::Input::KI_A;
        }
        if (key != Rml::Input::KI_UNKNOWN)
        {
            m_context->ProcessKeyDown(key, modifiers);
            m_context->ProcessKeyUp(key, modifiers);
        }
        else if (c >= 0x20 && c < 0x7F)
        {
            m_context->ProcessTextInput(static_cast<char>(c));
        }
    }

    void reload() override { m_reload = true; }

    // [TEMP] journey tests
    bool testClick(const std::string& onclick) override
    {
        if (!m_document)
            return false;
        Rml::ElementList elements;
        m_document->QuerySelectorAll(elements, "[onclick]");
        for (int pass = 0; pass < 2; ++pass)
            for (Rml::Element* element : elements)
            {
                const Rml::String all = element->GetAttribute<Rml::String>("onclick", "");
                const bool match = pass == 0 ? all == onclick
                                             : (";" + all + ";").find(";" + onclick + ";") != Rml::String::npos;
                if (match && element->IsVisible(true))
                {
                    element->Click();
                    return true;
                }
            }
        return false;
    }
    bool testSet(const std::string& id, const std::string& value) override
    {
        Rml::Element* element = m_document ? m_document->GetElementById(id) : nullptr;
        if (!element)
            return false;
        if (isCheckbox(element) || isRadio(element))
        {
            if (value == "1")
                element->SetAttribute("checked", "");
            else
                element->RemoveAttribute("checked");
            return true;
        }
        auto* control = rmlui_dynamic_cast<Rml::ElementFormControl*>(element);
        if (control)
            control->SetValue(value);
        return control != nullptr;
    }
    std::string testText(const std::string& id) override
    {
        Rml::Element* element = m_document ? m_document->GetElementById(id) : nullptr;
        return element ? std::string(element->GetInnerRML()) : std::string();
    }

    // A page command. Commands run while RmlUi dispatches the event, so they must not unload
    // documents; page changes only set a flag.
    void command(const Rml::String& text, Rml::Element* element)
    {
        const size_t more = text.find(';');
        if (more != Rml::String::npos)
        {
            command(text.substr(0, more), element);
            command(text.substr(more + 1), element);
            return;
        }
        const size_t space = text.find(' ');
        const Rml::String name = text.substr(0, space);
        const Rml::String argument = space == Rml::String::npos ? Rml::String() : text.substr(space + 1);
        if ((name == "join" || name == "joinselected" || name == "startbattle" || name == "hostgame"
             || name == "instant") && m_backend.isGameRunning())
        {
            if (element->IsClassSet("sure"))
            {
                element->SetClass("sure", false);
                element->SetInnerRML(element->GetAttribute<Rml::String>("label", ""));
                m_backend.leaveGame();
            }
            else
            {
                element->SetAttribute("label", element->GetInnerRML());
                element->SetClass("sure", true);
                element->SetInnerRML("Disconnect first?");
            }
            return;
        }
        if (name == "quit")
            m_backend.quit();
        else if (name == "resume")
            m_backend.resumeGame();
        else if (name == "disconnect")
            m_backend.leaveGame();
        else if (name == "classic")
            m_backend.useClassicMenu();
        else if (name == "reload")
            m_reload = true;
        else if (name == "join")
            join(element->GetOwnerDocument());
        else if (name == "show")
            showPanel(element->GetOwnerDocument(), argument, true);
        else if (name == "confirm")
            confirm(element, argument);
        else if (name == "joingame")
            m_backend.joinGame();
        else if (!panelCommand(element->GetOwnerDocument(), name, argument))
            m_backend.log("modern menu: unknown page command '" + text + "'");
    }

private:
    // ---- panels: settings, servers, profiles, statistics ----

    static std::string valueOf(Rml::ElementDocument* document, const char* id)
    {
        auto* input = rmlui_dynamic_cast<Rml::ElementFormControl*>(document->GetElementById(id));
        return input ? std::string(input->GetValue()) : std::string();
    }

    static bool isCheckbox(Rml::Element* element)
    {
        return element->GetTagName() == "input" && element->GetAttribute<Rml::String>("type", "") == "checkbox";
    }

    static bool isRadio(Rml::Element* element)
    {
        return element->GetTagName() == "input" && element->GetAttribute<Rml::String>("type", "") == "radio";
    }

    // The value of a setting element: invert="N" turns a slider around (N - value), invert="1" a
    // check box. A radio button reports its own value while it is chosen, else nothing.
    static std::string controlValue(Rml::Element* element)
    {
        const int invert = element->GetAttribute<int>("invert", 0);
        if (isCheckbox(element))
            return element->HasAttribute("checked") == (invert == 0) ? "1" : "0";
        if (isRadio(element))
            return element->HasAttribute("checked") ? std::string(element->GetAttribute<Rml::String>("value", ""))
                                                    : std::string();
        auto* control = rmlui_dynamic_cast<Rml::ElementFormControl*>(element);
        if (!control)
            return std::string();
        if (invert)
            return std::to_string(invert - static_cast<int>(std::atof(control->GetValue().c_str()) + 0.5));
        return std::string(control->GetValue());
    }

    static void settingElements(Rml::Element* panel, Rml::ElementList& out)
    {
        const int count = panel->GetNumChildren();
        for (int i = 0; i < count; ++i)
        {
            Rml::Element* child = panel->GetChild(i);
            if (child->HasAttribute("setting"))
                out.push_back(child);
            else
                settingElements(child, out);
        }
    }

    // Fills every element with a setting="group.name" attribute. The value as the control reports
    // it is kept in "loaded", so that apply only writes what the player changed.
    void loadSettings(Rml::Element* panel)
    {
        Rml::ElementList elements;
        settingElements(panel, elements);
        for (Rml::Element* element : elements)
        {
            Setting setting;
            if (!m_backend.loadSetting(element->GetAttribute<Rml::String>("setting", ""), setting))
                continue;
            if (auto* select = rmlui_dynamic_cast<Rml::ElementFormControlSelect*>(element))
            {
                select->RemoveAll();
                for (const Choice& choice : setting.choices)
                    select->Add(Rml::StringUtilities::EncodeRml(choice.label), choice.value);
                select->SetValue(setting.value);
            }
            else if (isCheckbox(element))
            {
                if ((setting.value == "1") == (element->GetAttribute<int>("invert", 0) == 0))
                    element->SetAttribute("checked", "");
                else
                    element->RemoveAttribute("checked");
            }
            else if (isRadio(element))
            {
                if (std::atoi(setting.value.c_str()) == element->GetAttribute<int>("value", -1))
                    element->SetAttribute("checked", "");
                else
                    element->RemoveAttribute("checked");
            }
            else if (auto* control = rmlui_dynamic_cast<Rml::ElementFormControl*>(element))
            {
                const int invert = element->GetAttribute<int>("invert", 0);
                control->SetValue(invert
                    ? std::to_string(invert - static_cast<int>(std::atof(setting.value.c_str()) + 0.5))
                    : setting.value);
            }
            element->SetAttribute("loaded", Rml::String(controlValue(element)));
        }
    }

    void storeChanged(Rml::Element* panel)
    {
        Rml::ElementList elements;
        settingElements(panel, elements);
        for (Rml::Element* element : elements)
        {
            const std::string value = controlValue(element);
            if (isRadio(element) && value.empty())
                continue;
            if (value != element->GetAttribute<Rml::String>("loaded", ""))
                m_backend.storeSetting(element->GetAttribute<Rml::String>("setting", ""), value);
        }
    }

    void applySettings(Rml::ElementDocument* document, Rml::Element* panel)
    {
        const std::string group = panel->GetAttribute<Rml::String>("settings", "");
        storeChanged(panel);
        message(m_backend.applySettings(group));
        m_backend.beginSettings(group);
        loadSettings(document->GetElementById(panel->GetId()));
    }

    static void markControlMap(Rml::Element* panel, const Rml::String& map)
    {
        Rml::ElementList buttons;
        panel->GetElementsByClassName(buttons, "map");
        for (Rml::Element* button : buttons)
            button->SetClass("selected", button->IsClassSet(map));
        // The vehicle pages have their own row height, a picture and the mouse settings higher up.
        panel->SetClass("vehicle", map != "InfantryPlayerInputControlMap");
        panel->SetClass("boat", map == "SeaPlayerInputControlMap");
    }

    void openPanel(Rml::Element* panel)
    {
        const std::string group = panel->GetAttribute<Rml::String>("settings", "");
        if (!group.empty())
        {
            m_backend.beginSettings(group);
            if (group == "video")
                setValue(panel, "overall", m_overall = "");     // shows "Custom" until a preset is chosen
            Setting map;
            if (group == "controls")
            {
                m_backend.loadSetting("controls.map", map);
                markControlMap(panel, map.value);
            }
            loadSettings(panel);
        }
        if (panel->GetId() == "profile")
            fillProfiles();
        if (panel->GetId() == "account")
            accountTab(panel->GetOwnerDocument(), "manage");
        if (panel->GetId() == "singleplayer")
            fillSinglePlayer();
        if (panel->GetId() == "multiplayer")
            lowerTab(panel->GetOwnerDocument(), "filters");
        if (panel->GetId() == "credits")
            fillCredits();
        if (panel->GetId() == "create")
            fillSetup(panel);
        if (panel->GetId() == "statistics")
            fillStats();
        if (panel->GetId() == "controls")
            fillBindings();
        if (panel->GetId() == "demos")
            fillDemos();
        if (panel->GetId() == "mods")
            fillMods();
        if (panel->GetId() == "unlocks")
            openKitPage();
        if (panel->GetId() == "awards")
            fillAwards();
        if (panel->GetId() == "leaderboard")
            openLeaderboard();
    }

    // Names from the game and the statistics server are Latin-1; the pages are UTF-8.
    static std::string utf8(const std::string& text)
    {
        for (size_t i = 0; i < text.size(); ++i)
        {
            const unsigned char c = text[i];
            if (c < 0x80)
                continue;
            const int more = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
            bool valid = more > 0 && i + more < text.size();
            for (int k = 1; valid && k <= more; ++k)
                valid = (static_cast<unsigned char>(text[i + k]) & 0xC0) == 0x80;
            if (valid)
            {
                i += more;
                continue;
            }
            std::string out;
            for (const unsigned char byte : text)
                if (byte < 0x80)
                    out += static_cast<char>(byte);
                else
                    out += { static_cast<char>(0xC0 | (byte >> 6)), static_cast<char>(0x80 | (byte & 0x3F)) };
            return out;
        }
        return text;
    }

    static std::string latin1(const std::string& text)
    {
        std::string out;
        for (size_t i = 0; i < text.size(); ++i)
        {
            const unsigned char c = text[i];
            if ((c == 0xC2 || c == 0xC3) && i + 1 < text.size())
                out += static_cast<char>(((c & 3) << 6) | (text[++i] & 0x3F));
            else
                out += static_cast<char>(c);
        }
        return out;
    }

    static std::string escape(const std::string& text) { return Rml::StringUtilities::EncodeRml(utf8(text)); }

    static std::string lines(const std::string& text)
    {
        std::string rml;
        size_t from = 0;
        for (size_t at; (at = text.find('\n', from)) != std::string::npos; from = at + 1)
            rml += escape(text.substr(from, at - from - (at > from && text[at - 1] == '\r' ? 1 : 0))) + "<br/>";
        return rml + escape(text.substr(from));
    }

    static std::string cells(const std::vector<std::string>& columns)
    {
        std::string rml;
        for (size_t i = 0; i < columns.size(); ++i)
            rml += (i ? "<span class=\"num\">" : "<span class=\"name\">") + escape(columns[i]) + "</span>";
        return rml;
    }

    static std::string action(const char* label, const std::string& command)
    {
        return "<button class=\"small\" onclick=\"" + command + "\">" + label + "</button>";
    }

    // The dialog over the page. buttons: the class that picks them, "ok", "yesno" or "none".
    void popup(const std::string& title, const std::string& text, const char* buttons = "ok")
    {
        Rml::Element* box = m_document->GetElementById("popup");
        if (!box)
            return;
        setText("popuptitle", title);
        setText("message", text);
        for (const char* kind : { "ok", "yesno", "none" })
            box->SetClass(std::string("b-") + kind, std::string(buttons) == kind);
        box->SetClass("show", !text.empty());
    }
    void message(const std::string& text) { popup("MESSAGE", text); }
    void showBox(const char* id, bool show)
    {
        if (Rml::Element* box = m_document->GetElementById(id))
            box->SetClass("show", show);
    }

    void setRows(const char* id, const std::string& rml)
    {
        if (Rml::Element* element = m_document->GetElementById(id))
            element->SetInnerRML(rml);
    }

    // A command that cannot be undone: the first click only changes the button.
    void confirm(Rml::Element* element, const Rml::String& command)
    {
        if (!element->IsClassSet("sure"))
        {
            element->SetClass("sure", true);
            element->SetInnerRML("Sure?");
            return;
        }
        const size_t space = command.find(' ');
        panelCommand(element->GetOwnerDocument(), command.substr(0, space),
                     space == Rml::String::npos ? Rml::String() : command.substr(space + 1));
    }

    void fillBindings()
    {
        m_bindings = m_backend.bindingRows();
        std::string columns[3], section[3];
        const Rml::Element* panel = m_document->GetElementById("controls");
        const bool vehicle = panel && panel->IsClassSet("vehicle");
        for (size_t i = 0; i < m_bindings.size(); ++i)
        {
            const BindingRow& row = m_bindings[i];
            const int c = row.column < 0 || row.column > 2 ? 0 : row.column;
            const std::string index = std::to_string(i);
            if (section[c] != row.section)
            {
                section[c] = row.section;
                // A vehicle page names the two key columns once, at the top.
                const bool first = columns[c].empty();
                columns[c] += "<div class=\"section\">" + escape(row.section) + "</div>";
                if (!vehicle || first)
                    columns[c] += "<div class=\"keys\"><span class=\"label\"></span><span>PRIMARY</span><span>SECONDARY</span></div>";
            }
            columns[c] += "<div class=\"row\"><span class=\"name\">" + escape(row.label) + "</span>";
            columns[c] += "<button class=\"key\" onclick=\"bind " + index + " 0\">"
                        + escape(row.primary) + "</button>";
            columns[c] += "<button class=\"key\" onclick=\"bind " + index + " 1\">"
                        + escape(row.alternate) + "</button></div>";
        }
        for (int c = 0; c < 3; ++c)
            setRows(("bindcol" + std::to_string(c)).c_str(), columns[c]);
    }

    // Capturing blocks the game, so it waits until the prompt is on the screen.
    void captureIfDue()
    {
        if (m_captureFrames <= 0 || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) || --m_captureFrames > 0)
            return;
        popup("CONTROLS", m_backend.captureBinding(m_captureMap, m_captureInput, m_captureNegative,
                                                  m_captureAlternate));
        m_ignoreClicksUntil = GetTickCount64() + 300;
        if (m_document)
            fillBindings();
    }

    void fillDemos()
    {
        std::string rml;
        for (const ListItem& demo : m_backend.demos())
        {
            const std::string id = std::to_string(demo.id);
            const auto column = [&demo](size_t i) {
                return i < demo.columns.size() ? escape(demo.columns[i]) : std::string();
            };
            rml += "<div class=\"row\"><span class=\"date\">" + column(2) + "</span><span class=\"name\">" + column(0)
                 + "</span><span class=\"map\">" + column(1) + "</span>";
            rml += demo.enabled ? action("Play", "playdemo " + id) : std::string("<span class=\"num\">old</span>");
            rml += action("Delete", "confirm deletedemo " + id) + "</div>";
        }
        setRows("demolist", rml);
        rml.clear();
        for (const ListItem& bookmark : m_backend.bookmarks())
        {
            const std::string id = std::to_string(bookmark.id);
            rml += "<div class=\"row\">" + cells(bookmark.columns) + action("Download", "download " + id)
                 + action("Remove", "confirm removebookmark " + id) + "</div>";
        }
        setRows("bookmarklist", rml.empty() ? std::string("<p>You have no BattleRecorder bookmarks.</p>") : rml);
    }

    void fillMods()
    {
        std::string rml, info;
        for (const ListItem& mod : m_backend.mods())
        {
            const std::string id = std::to_string(mod.id);
            const auto column = [&mod](size_t i) {
                return i < mod.columns.size() ? mod.columns[i] : std::string();
            };
            const bool picked = mod.id == m_mod;
            rml += std::string("<div class=\"row") + (picked ? " selected" : "") + "\" onclick=\"pickmod " + id
                 + "\"><span class=\"modid\">" + escape(column(0)) + "</span><span class=\"name\">" + escape(column(1))
                 + "</span><span class=\"version\">" + escape(column(2)) + "</span></div>";
            if (!picked)
                continue;
            info = picture(column(5), "modlogo") + "<h3>" + escape(column(1)) + "</h3><p>ID: " + escape(column(0))
                 + "<br/>VERSION: " + escape(column(2)) + "</p><p>" + lines(column(4)) + "</p><p class=\"url\">"
                 + escape(column(3)) + "</p><div class=\"modbuttons\">";
            if (mod.extra)
                info += "<button onclick=\"modhome " + id + "\">GO TO WEBSITE</button>";
            if (mod.enabled)
                info += "<button onclick=\"confirm activatemod " + id + "\">ACTIVATE</button>";
            info += "</div>";
        }
        setRows("modlist", rml);
        setRows("modinfo", info);
    }

    // ---- BFHQ: the kit page ----

    void openKitPage()
    {
        m_armies = m_backend.armies();
        m_kitStats = StatTable();
        std::string reason;
        const bool answered = m_backend.playerStats(m_compare, m_kitStats, reason);
        setText("kitplayer", answered && !m_kitStats.nick.empty() ? m_kitStats.nick : m_backend.playerName());

        std::string rank;
        if (answered)
        {
            rank = "<span class=\"line\">Current rank</span><span class=\"line strong\">" + escape(m_kitStats.rankName)
                 + "</span>" + picture(m_kitStats.rankImage, "rank") + "<span class=\"line\">Next Rank</span>"
                   "<span class=\"line strong\">" + escape(m_kitStats.nextRankName) + "</span>";
            if (m_kitStats.rankProgress >= 0.0f)
                rank += "<span class=\"line\">Progress towards next rank</span><div class=\"progress\"><div style=\"width: "
                      + std::to_string(static_cast<int>(m_kitStats.rankProgress * 100.0f)) + "%;\"></div></div>";
        }
        else
            rank = "<p>" + escape(reason) + "</p>";
        setRows("rankbox", rank);
        setRows("personal", statLines(m_kitStats.personal));

        AwardSet awards;
        std::string latest;
        if (m_backend.awards(m_compare, awards, reason) && !awards.latest.empty())
        {
            for (size_t i = 0; i < awards.latest.size() && i < 3; ++i)
                latest += awardPicture(awards.latest[i]);
            latest += "<span class=\"line\">LATEST AWARD</span><span class=\"line strong\">"
                    + escape(awards.latest[0].name) + "</span><span class=\"line\">DATE EARNED</span>"
                      "<span class=\"line strong\">" + escape(awards.latest[0].lastDate) + "</span>";
        }
        setRows("latest", latest);

        m_unlockRows.clear();
        m_unlocksAvailable = 0;
        m_unlockReason.clear();
        if (m_backend.unlocks(m_compare, m_unlockRows, m_unlocksAvailable, m_unlockReason))
            m_unlockReason.clear();
        fillKit();
    }

    void fillKit()
    {
        const auto wrap = [](int& value, size_t count) {
            const int n = static_cast<int>(count);
            value = n > 0 ? ((value % n) + n) % n : 0;
        };
        wrap(m_army, m_armies.size());
        if (m_armies.empty())
            return;
        const Army& army = m_armies[m_army];
        setText("armyname", army.name);
        wrap(m_kit, army.kits.size());
        if (army.kits.empty())
            return;
        const Kit& kit = army.kits[m_kit];
        setText("kitname", kit.name);
        setRows("kitdesc", "<p>" + lines(kit.description) + "</p>");

        std::vector<const KitItem*> basic, earned;
        for (const KitItem& item : kit.items)
            (item.unlock ? earned : basic).push_back(&item);
        wrap(m_weapon, basic.size());
        wrap(m_unlockIndex, earned.size());
        std::string soldier;
        if (!basic.empty())
        {
            const KitItem& item = *basic[m_weapon];
            const std::string base = "game:Menu/External/FlashMenu/images/soldiers/" + std::to_string(army.id) + "_"
                                   + std::to_string(m_kit) + "_";
            soldier = picture(base + item.id + ".png", "soldier");
            if (soldier.empty())
                soldier = picture(base + "kni_knife.png", "soldier");
            setText("weaponname", item.name);
            setRows("weaponimage", picture(item.image, "weapon"));
            setRows("weapondesc", "<p>" + lines(item.description) + "</p>");
        }
        setRows("soldier", soldier);

        std::string image, description, button;
        if (!earned.empty())
        {
            const KitItem& item = *earned[m_unlockIndex];
            setText("unlockname", item.name);
            image = picture(item.image, "weapon");
            description = "<p>" + lines(item.description) + "</p>";
            for (const ListItem& row : m_unlockRows)
            {
                if (row.columns.size() < 3 || _stricmp(row.columns[2].c_str(), item.id.c_str()) != 0)
                    continue;
                description = "<p class=\"locked\">" + escape(row.columns[1]) + "</p>" + description;
                if (row.enabled)
                    button = action("Unlock", "confirm unlock " + std::to_string(row.id));
            }
        }
        else
            setText("unlockname", "");
        if (!m_unlockReason.empty())
            description = "<p class=\"locked\">" + escape(m_unlockReason) + "</p>" + description;
        else if (m_unlocksAvailable > 0)
            description = "<p>Unlocks available: " + std::to_string(m_unlocksAvailable) + "</p>" + description;
        setRows("unlockimage", image);
        setRows("unlockdesc", description);
        setRows("unlockaction", button);
    }

    // ---- account management ----

    void accountTab(Rml::ElementDocument* document, const std::string& tab)
    {
        if (Rml::Element* panel = document->GetElementById("account"))
            for (const char* name : { "manage", "retrieve", "create", "createsp" })
                panel->SetClass(std::string("a-") + name, tab == name);
        setText("acchead", tab.compare(0, 6, "create") == 0 ? "CREATE ACCOUNT" : "ACCOUNT MANAGEMENT");
        if (tab == "create")
            fillCountries(document);
        fillAccounts();
    }

    void fillCountries(Rml::ElementDocument* document)
    {
        auto* select = rmlui_dynamic_cast<Rml::ElementFormControlSelect*>(document->GetElementById("newcountry"));
        if (!select || select->GetNumOptions() > 0)
            return;
        for (const Choice& country : m_backend.countries())
        {
            if (country.value.empty())
                select->Add("&#160;", "", -1, false);
            else
                select->Add(picture("game:Menu/External/FlashMenu/images/Flags/" + country.value + ".png", "flag") + "<span>"
                                + escape(country.label) + "</span>", country.value);
        }
        select->SetValue("US");
    }

    void fillAccounts()
    {
        std::string rml;
        m_account = -1;
        if (!m_backend.loggedIn())
            for (const ProfileRow& profile : m_backend.profiles())
            {
                const std::string id = std::to_string(profile.index);
                rml += "<button class=\"row\" id=\"acc" + id + "\" onclick=\"pickaccount " + id
                     + "\"><span class=\"status\">" + (profile.online ? "Online" : "Offline") + "</span>"
                     + "<span class=\"name\">" + escape(profile.name) + "</span></button>";
            }
        setRows("accounts", rml);
        setText("deletebutton", "DELETE");
        if (Rml::Element* button = m_document->GetElementById("deletebutton"))
            button->SetClass("sure", false);
    }

    // ---- singleplayer ----

    void fillSinglePlayer()
    {
        m_battleMaps.clear();
        for (const MapChoice& map : m_backend.maps("gpm_cq", true))
            if (map.size == 16)
                m_battleMaps.push_back(map);
        // The retail list is in alphabetical order.
        std::sort(m_battleMaps.begin(), m_battleMaps.end(), [](const MapChoice& a, const MapChoice& b) {
            return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
        });
        std::string rml;
        for (size_t i = 0; i < m_battleMaps.size(); ++i)
            rml += "<button id=\"level" + std::to_string(i) + "\" onclick=\"pickmap " + std::to_string(i) + "\">"
                 + escape(m_battleMaps[i].name) + " - 16</button>";
        setRows("levels", rml);
        pickMap(0);
    }

    void pickMap(int index)
    {
        if (index < 0 || index >= static_cast<int>(m_battleMaps.size()))
        {
            m_battleMap = -1;
            return;
        }
        m_battleMap = index;
        for (size_t i = 0; i < m_battleMaps.size(); ++i)
            if (Rml::Element* row = m_document->GetElementById("level" + std::to_string(i)))
                row->SetClass("selected", static_cast<int>(i) == index);
        const MapChoice& map = m_battleMaps[index];
        setText("spname", map.name);
        setText("spsize", "16, Singleplayer");
        std::string image = picture(map.image, "spimage");
        if (image.empty())
            image = picture("game:Levels/" + map.path + "/Info/gpm_cq_16_menuMap.png", "spimage");
        setRows("spmap", image);
        setRows("spinfo", "<p>" + lines(map.description) + "</p>");
    }

    // ---- multiplayer tabs, credits ----

    static void lowerTab(Rml::ElementDocument* document, const std::string& tab)
    {
        Rml::Element* panel = document->GetElementById("multiplayer");
        if (!panel || (tab == "filters" && document->IsClassSet("b-lan")))
            return;
        panel->SetClass("l-players", tab == "players");
        for (const char* name : { "filters", "players" })
        {
            Rml::ElementList buttons;
            panel->GetElementsByClassName(buttons, std::string("tab-") + name);
            for (Rml::Element* button : buttons)
                button->SetClass("selected", tab == name);
        }
    }

    // credits.con of the game: swiffHost.addCredit "text" style (2 title, 1 subtitle, 0 name).
    void fillCredits()
    {
        std::string file, rml, tail;
        m_creditRows = 0;
        if (m_backend.readGameFile("Menu/External/FlashMenu/credits.con", file))
        {
            size_t at = 0;
            while ((at = file.find("swiffHost.addCredit \"", at)) != std::string::npos)
            {
                at += 21;
                const size_t end = file.find('"', at);
                if (end == std::string::npos)
                    break;
                std::string text = file.substr(at, end - at);
                const int style = std::atoi(file.c_str() + end + 1);
                if (text.compare(0, 8, "CREDITS_") == 0)
                    text = m_backend.gameText(text, text.substr(text.find_last_of('_') + 1));
                // An empty line stays empty: the game's fonts have no glyph for a hard space.
                const std::string row = "<div class=\"credit s" + std::to_string(style) + "\">" + escape(text) + "</div>";
                rml += row;
                if (++m_creditRows <= kCreditTail)
                    tail += row;
            }
        }
        // The roll never ends: after the last line the first line follows (the movie recycles forty rows).
        setRows("creditlist", rml.empty() ? std::string("<p>No credits.</p>")
                                          : "<div id=\"creditrows\"></div>" + rml + tail);
        setRows("creditlegal", escape(m_backend.gameText("OPTIONS_5_legal",
            "This product contains software technology licensed from GameSpy Industries, Inc.")));
        for (int slot = 0; slot < 6; ++slot)
            changeCreditPhoto(slot);
    }

    // The big "2" of the credits shows six photos of the makers (images/credits/1.png to 115.png).
    // "game:two/<slot>/..." cuts a photo to the shape of the figure; the renderer does that.
    void changeCreditPhoto(int slot)
    {
        Rml::Element* photo = m_document->GetElementById("photo" + std::to_string(slot));
        if (!photo)
            return;
        const Rml::String old = photo->GetAttribute<Rml::String>("src", "");
        m_creditSeed = m_creditSeed * 1103515245u + 12345u;
        photo->SetAttribute("src", "game:two/" + std::to_string(slot) + "/Menu/External/FlashMenu/images/credits/"
                                       + std::to_string((m_creditSeed >> 16) % 115 + 1) + ".png");
        // A photo that left the screen gives its texture back.
        if (!old.empty() && old != photo->GetAttribute<Rml::String>("src", ""))
            Rml::ReleaseTexture(old);
    }

    static bool checked(Rml::ElementDocument* document, const char* id)
    {
        Rml::Element* element = document->GetElementById(id);
        return element && element->HasAttribute("checked");
    }

    bool listCommand(Rml::ElementDocument* document, const Rml::String& name, const Rml::String& argument)
    {
        const int id = std::atoi(argument.c_str());
        if (name == "bind")
        {
            const size_t space = argument.find(' ');
            if (space == Rml::String::npos || id < 0 || id >= static_cast<int>(m_bindings.size()))
                return true;
            m_captureMap = m_bindings[id].map;
            m_captureInput = m_bindings[id].input;
            m_captureNegative = m_bindings[id].negative;
            m_captureAlternate = argument.substr(space + 1) == "1";
            m_captureFrames = 3;
            popup("CONTROLS", "Press a key or a mouse button for \"" + m_bindings[id].label
                                  + "\". Esc removes the binding. 10 seconds.", "none");
        }
        else if (name == "loginonline")
        {
            const std::string answer = m_backend.loginOnline(valueOf(document, "onlineid"),
                valueOf(document, "onlinepassword"), checked(document, "onlineremember"));
            message(answer.empty() ? std::string("Logged in.") : answer);
            afterLogin(document);
        }
        else if (name == "createonline")
        {
            const std::string password = valueOf(document, "newpassword");
            std::string answer = "The two passwords are not the same.";
            if (password == valueOf(document, "newpassword2"))
                answer = m_backend.createOnlineAccount(valueOf(document, "newnick"), valueOf(document, "newemail"),
                    password, valueOf(document, "newcountry"), checked(document, "newremember"));
            message(answer.empty() ? std::string("The account is ready.") : answer);
            afterLogin(document);
        }
        else if (name == "playdemo")
            m_backend.playDemo(id);
        else if (name == "deletedemo")
        {
            m_backend.deleteDemo(id);
            fillDemos();
        }
        else if (name == "download")
        {
            const std::string answer = m_backend.downloadBookmark(id);
            if (!answer.empty())
                message(answer);
            m_downloading = answer.empty();
        }
        else if (name == "removebookmark")
        {
            m_backend.removeBookmark(id);
            fillDemos();
        }
        else if (name == "canceldownload")
            m_backend.cancelDownload();
        else if (name == "activatemod")
            m_backend.activateMod(id);
        else if (name == "modhome")
            m_backend.modHomepage(id);
        else if (name == "unlock")
        {
            message(m_backend.unlock(id));
            openKitPage();
        }
        else
            return false;
        return true;
    }

    void afterLogin(Rml::ElementDocument* document)
    {
        fillProfiles();
        if (m_backend.loggedIn())
            showPanel(document, "profile", true);
    }

    void pickProfile(Rml::ElementDocument* document, int index)
    {
        m_picked = -1;
        for (const ProfileRow& profile : m_backend.profiles())
        {
            Rml::Element* row = document->GetElementById("profile" + std::to_string(profile.index));
            if (row)
                row->SetClass("selected", profile.index == index);
            if (profile.index != index)
                continue;
            m_picked = index;
            if (auto* field = rmlui_dynamic_cast<Rml::ElementFormControl*>(document->GetElementById("loginpassword")))
                field->SetValue(profile.password);
            if (Rml::Element* box = document->GetElementById("loginremember"))
            {
                if (profile.password.empty())
                    box->RemoveAttribute("checked");
                else
                    box->SetAttribute("checked", "");
            }
        }
    }

    void loginPicked(Rml::ElementDocument* document)
    {
        if (m_picked < 0)
        {
            message("Choose a profile.");
            return;
        }
        if (!m_backend.login(m_picked, valueOf(document, "loginpassword"), checked(document, "loginremember")))
            message("The login did not succeed.");
        fillProfiles();
    }

    void fillProfiles()
    {
        Rml::Element* list = m_document->GetElementById("profiles");
        if (!list)
            return;
        Rml::String rml;
        if (!m_backend.loggedIn())
        {
            const std::vector<ProfileRow> profiles = m_backend.profiles();
            for (const ProfileRow& profile : profiles)
                rml += "<button class=\"row\" id=\"profile" + std::to_string(profile.index) + "\" onclick=\"pick "
                     + std::to_string(profile.index) + "\"><span class=\"status\">"
                     + (profile.online ? "Online" : "Offline") + "</span>"
                     + "<span class=\"name\">" + Rml::StringUtilities::EncodeRml(profile.name) + "</span></button>";
            // As the retail page: a profile can be made here only while there is none.
            if (Rml::Element* first = m_document->GetElementById("firstprofile"))
                first->SetClass("show", profiles.empty());
        }
        list->SetInnerRML(rml);
        m_prefix = m_backend.namePrefix();
        setValue(list, "prefix", m_prefix);
        // The first profile is chosen at once, so a saved password needs one click only.
        m_picked = -1;
        if (!m_backend.loggedIn() && !m_backend.profiles().empty())
            pickProfile(m_document, m_backend.profiles().front().index);
    }

    // The Flash "newbie" page: an offline profile with the default name, then a game against bots.
    void instantBattleFirstTime()
    {
        if (!m_backend.createProfile("defaultPlayer"))
        {
            message("The profile could not be created.");
            return;
        }
        for (const ProfileRow& profile : m_backend.profiles())
            if (profile.name == "defaultPlayer" && m_backend.login(profile.index, std::string(), false))
                message(m_backend.instantBattle());
        fillProfiles();
    }

    // ---- create game ----

    static void setValue(Rml::Element* panel, const char* id, const std::string& value)
    {
        if (auto* control = rmlui_dynamic_cast<Rml::ElementFormControl*>(panel->GetOwnerDocument()->GetElementById(id)))
            control->SetValue(value);
    }

    static const char* modeName(const std::string& mode) { return mode == "gpm_coop" ? "Co-op" : "Conquest"; }

    void fillSetup(Rml::Element* panel)
    {
        const GameSetup setup = m_backend.gameSetupDefaults();
        setValue(panel, "setup-name", setup.serverName);
        setValue(panel, "setup-password", setup.password);
        setValue(panel, "setup-players", std::to_string(setup.maxPlayers));
        setValue(panel, "setup-rounds", std::to_string(setup.roundsPerMap));
        setValue(panel, "setup-time", std::to_string(setup.timeLimit));
        setValue(panel, "setup-tickets", std::to_string(setup.ticketRatio));
        setValue(panel, "setup-spawn", std::to_string(setup.spawnTime));
        setValue(panel, "setup-revive", std::to_string(setup.reviveTime));
        m_mapKey.clear();
        m_chosen.clear();
        m_chosenAt = -1;
        fillMaps(panel->GetOwnerDocument());
        fillChosen();
    }

    // The available maps follow the game mode; co-op lists the maps with AI.
    void fillMaps(Rml::ElementDocument* document)
    {
        if (!document->GetElementById("setup-available"))
            return;
        const std::string mode = valueOf(document, "setup-mode");
        if (mode == m_mapKey)
            return;
        m_mapKey = mode;
        m_maps = m_backend.maps(mode, mode == "gpm_coop");
        m_availableAt = m_maps.empty() ? -1 : 0;
        fillAvailable();
        fillSelectedMap(m_availableAt < 0 ? nullptr : &m_maps[0], mode);
    }

    static std::string mapRow(const std::string& command, const std::string& label, bool selected)
    {
        return std::string("<div class=\"row") + (selected ? " selected" : "") + "\" onclick=\"" + command
             + "\"><span class=\"name\">" + escape(label) + "</span></div>";
    }

    void fillAvailable()
    {
        std::string rml;
        for (size_t i = 0; i < m_maps.size(); ++i)
            rml += mapRow("availmap " + std::to_string(i), m_maps[i].name + " - " + std::to_string(m_maps[i].size),
                          static_cast<int>(i) == m_availableAt);
        setRows("setup-available", rml);
    }

    void fillChosen()
    {
        std::string rml;
        for (size_t i = 0; i < m_chosen.size(); ++i)
        {
            const MapChoice& map = m_chosen[i].first;
            rml += mapRow("chosenmap " + std::to_string(i), std::to_string(i + 1) + ". " + map.name + " - "
                          + std::to_string(map.size) + " (" + modeName(m_chosen[i].second) + ")",
                          static_cast<int>(i) == m_chosenAt);
        }
        setRows("setup-chosen", rml);
    }

    void fillSelectedMap(const MapChoice* map, const std::string& mode)
    {
        if (!map)
        {
            setRows("selmap", "");
            setRows("selmapimage", "");
            setRows("selmapinfo", "");
            return;
        }
        setRows("selmap", "<span class=\"mapname\">" + escape(map->name) + "</span><span class=\"mapmode\">"
                              + std::to_string(map->size) + ", " + modeName(mode) + "</span>");
        std::string image = picture(map->image, "spimage");
        if (image.empty())
            image = picture("game:Levels/" + map->path + "/Info/gpm_cq_16_menuMap.png", "spimage");
        setRows("selmapimage", image);
        setRows("selmapinfo", "<p>" + lines(map->description) + "</p>");
    }

    // availmap, chosenmap, addmap, removemap, mapup, mapdown of the create local page.
    void rotationCommand(Rml::ElementDocument* document, const Rml::String& name, int index)
    {
        const std::string mode = valueOf(document, "setup-mode");
        const int chosen = static_cast<int>(m_chosen.size());
        if (name == "availmap" && index >= 0 && index < static_cast<int>(m_maps.size()))
        {
            m_availableAt = index;
            fillAvailable();
            fillSelectedMap(&m_maps[index], mode);
        }
        else if (name == "chosenmap" && index >= 0 && index < chosen)
        {
            m_chosenAt = index;
            fillChosen();
            fillSelectedMap(&m_chosen[index].first, m_chosen[index].second);
        }
        else if (name == "addmap" && m_availableAt >= 0 && m_availableAt < static_cast<int>(m_maps.size()))
        {
            m_chosen.emplace_back(m_maps[m_availableAt], mode);
            m_chosenAt = chosen;
            fillChosen();
        }
        else if (name == "removemap" && m_chosenAt >= 0 && m_chosenAt < chosen)
        {
            m_chosen.erase(m_chosen.begin() + m_chosenAt);
            if (m_chosenAt >= chosen - 1)
                m_chosenAt = chosen - 2;
            fillChosen();
        }
        else if ((name == "mapup" || name == "mapdown") && m_chosenAt >= 0 && m_chosenAt < chosen)
        {
            const int other = m_chosenAt + (name == "mapup" ? -1 : 1);
            if (other < 0 || other >= chosen)
                return;
            std::swap(m_chosen[m_chosenAt], m_chosen[other]);
            m_chosenAt = other;
            fillChosen();
        }
    }

    GameSetup readSetup(Rml::ElementDocument* document)
    {
        const auto number = [document](const char* id, int low, int high) {
            const int value = std::atoi(valueOf(document, id).c_str());
            return value < low ? low : value > high ? high : value;
        };
        const GameSetup defaults = m_backend.gameSetupDefaults();
        GameSetup setup;
        setup.botSkill = defaults.botSkill;
        setup.botCount = defaults.botCount;
        for (const auto& chosen : m_chosen)
        {
            RotationEntry entry;
            entry.path = chosen.first.path;
            entry.size = chosen.first.size;
            entry.mode = chosen.second;
            setup.rotation.push_back(entry);
            if (chosen.second == "gpm_coop")
                setup.bots = true;
        }
        if (!setup.rotation.empty())
        {
            setup.map = setup.rotation[0].path;
            setup.mapSize = setup.rotation[0].size;
            setup.mode = setup.rotation[0].mode;
        }
        setup.serverName = valueOf(document, "setup-name");
        setup.password = valueOf(document, "setup-password");
        setup.maxPlayers = number("setup-players", 1, 250);
        setup.roundsPerMap = number("setup-rounds", 0, 99);
        setup.timeLimit = number("setup-time", 0, 999);
        setup.ticketRatio = number("setup-tickets", 10, 999);
        setup.spawnTime = number("setup-spawn", 0, 300);
        setup.reviveTime = number("setup-revive", 0, 300);
        setup.friendlyFire = checked(document, "setup-ff");
        setup.autoBalance = checked(document, "setup-balance");
        setup.infantryOnly = checked(document, "setup-infantry");
        return setup;
    }

    // An <img> for a "game:" picture; nothing when the game does not have the file.
    std::string picture(const std::string& source, const char* kind)
    {
        if (source.compare(0, 5, "game:") != 0)
            return std::string();
        auto known = m_pictures.find(source);
        if (known == m_pictures.end())
        {
            std::string data;
            known = m_pictures.emplace(source, m_backend.readGameFile(source.substr(5), data)).first;
        }
        if (!known->second)
            return std::string();
        return "<img class=\"" + std::string(kind) + "\" src=\"" + Rml::StringUtilities::EncodeRml(source) + "\"/>";
    }

    static std::string statLines(const std::vector<StatLine>& lines)
    {
        std::string rml;
        for (const StatLine& line : lines)
            rml += "<div class=\"row\"><span class=\"name\">" + escape(line.label) + "</span><span class=\"num\">"
                 + escape(line.value) + "</span></div>";
        return rml;
    }

    // The first of the award's pictures that the game has.
    std::string awardPicture(const AwardEntry& award)
    {
        std::string rml = picture(award.owned ? award.image : award.lockedImage, "award");
        if (rml.empty())
            rml = picture(award.image, "award locked");
        return rml.empty() ? "<span class=\"noaward\">" + escape(award.name) + "</span>" : rml;
    }

    // ---- statistics ----

    void fillStats()
    {
        if (!m_document->GetElementById("statistics"))
            return;
        m_stats = StatTable();
        std::string reason;
        if (!m_backend.playerStats(m_compare, m_stats, reason))
        {
            setRows("statglobals", "<p>" + escape(reason) + "</p>");
            for (const char* id : { "statrank", "statfoes", "statlines", "statupper", "statlower" })
                setRows(id, "");
            setText("statplayer", m_backend.playerName());
            return;
        }
        setText("statplayer", m_stats.nick);
        setRows("statglobals", statLines(m_stats.globals));
        setRows("statrank", picture(m_stats.rankImage, "rank") + (m_stats.rankProgress < 0.0f ? std::string()
                 : "<div class=\"progress\"><div style=\"width: " + std::to_string(static_cast<int>(m_stats.rankProgress * 100))
                   + "%;\"></div></div>"));
        const auto foe = [this](const char* title, const std::string& name, const std::string& rank) {
            return std::string("<h3>") + title + "</h3><div class=\"foe\"><span>" + escape(name) + "</span>"
                 + picture(rank, "foerank") + "</div>";
        };
        setRows("statfoes", foe("#1 OPPONENT", m_stats.opponent, m_stats.opponentRank)
                              + foe("#1 VICTIM", m_stats.victim, m_stats.victimRank));
        fillStatTabs();
    }

    static std::string statTable(const std::vector<std::string>& headers, const std::vector<StatRow>& rows,
                                 const std::vector<std::string>& images)
    {
        std::string rml = "<div class=\"row header\">";
        if (!images.empty())
            rml += "<span class=\"iconcell\"></span>";
        for (size_t i = 0; i < headers.size(); ++i)
            rml += std::string("<span class=\"") + (i ? "num" : "name") + "\">" + headers[i] + "</span>";
        rml += "</div>";
        for (size_t row = 0; row < rows.size(); ++row)
        {
            rml += "<div class=\"row\">";
            if (!images.empty())
                rml += "<span class=\"iconcell\">" + images[row] + "</span>";
            for (size_t i = 0; i < rows[row].cells.size(); ++i)
                rml += std::string("<span class=\"") + (i ? "num" : "name") + "\">" + escape(rows[row].cells[i])
                     + "</span>";
            rml += "</div>";
        }
        return rml;
    }

    // The three sets of tabs of the statistics page.
    void fillStatTabs()
    {
        Rml::Element* panel = m_document->GetElementById("statistics");
        if (!panel)
            return;
        for (const char* tab : { "teamwork", "combat", "played", "army", "maps", "weapons", "vehicles", "kits" })
            panel->SetClass(std::string("on-") + tab, m_tabLines == tab || m_tabUpper == tab || m_tabLower == tab);
        setRows("statlines", statLines(m_tabLines == "combat" ? m_stats.combat : m_stats.teamwork));

        std::string upper;
        if (m_tabUpper == "played")
            for (const StatTile& tile : m_stats.tiles)
                upper += "<div class=\"tile\"><h3>" + escape(tile.title) + "</h3><div class=\"tileimage\">"
                       + picture(tile.image, "tile") + "</div><span class=\"line strong\">" + escape(tile.name)
                       + "</span><span class=\"line\">" + escape(tile.time) + "</span></div>";
        else if (m_tabUpper == "army")
        {
            upper = "<div class=\"row header\"><span class=\"flagcell\"></span><span class=\"name\"></span>"
                    "<span class=\"num\">TIME</span><span class=\"num\">WINS</span><span class=\"num\">LOSSES</span></div>";
            for (const StatRow& row : m_stats.armies)
            {
                upper += "<div class=\"row\"><span class=\"flagcell\">" + picture(row.image, "bigflag") + "</span>";
                for (size_t i = 0; i < row.cells.size(); ++i)
                    upper += std::string("<span class=\"") + (i ? "num" : "name") + "\">" + escape(row.cells[i]) + "</span>";
                upper += "</div>";
            }
        }
        else
        {
            // cells: name, time, wins, losses. The retail columns are name, wins, losses, time.
            std::vector<StatRow> rows = m_stats.maps;
            for (StatRow& row : rows)
                if (row.cells.size() == 4)
                {
                    std::rotate(row.cells.begin() + 1, row.cells.begin() + 2, row.cells.end());
                    const std::string& time = row.cells[3];
                    if (time.find_first_not_of("0:") == std::string::npos)
                        row.cells[3] = "-";
                }
            upper = statTable({ "MAP NAME", "WINS", "LOSSES", "TIME ON MAP" }, rows, {});
        }
        setRows("statupper", upper);

        if (m_tabLower == "weapons")
        {
            const std::string first = "OVERALL ACCURACY<span class=\"overall\">" + escape(m_stats.accuracy) + "</span>";
            setRows("statlower", statTable({ first, "KILLS", "DEATHS", "ACCURACY", "K/D RATIO", "TIME USED" },
                                           m_stats.weapons, {}));
        }
        else if (m_tabLower == "vehicles")
            setRows("statlower", statTable({ "VEHICLE CATEGORY", "KILLS", "ROAD KILLS", "DEATHS", "K/D RATIO", "TIME USED" },
                                           m_stats.vehicles, {}));
        else
            setRows("statlower", statTable({ "KITS", "KILLS", "DEATHS", "K/D RATIO", "TIME USED" }, m_stats.kits, {}));
    }

    // ---- leaderboards ----

    void openLeaderboard()
    {
        auto* select = rmlui_dynamic_cast<Rml::ElementFormControlSelect*>(m_document->GetElementById("lbcategory"));
        if (!select)
            return;
        m_categories = m_backend.leaderboardCategories();
        if (select->GetNumOptions() == 0)
            for (size_t i = 0; i < m_categories.size(); ++i)
                select->Add(escape(m_categories[i].name), std::to_string(i));
        m_category = 0;
        select->SetValue("0");
        m_board = 0;
        m_position = 1;
        std::string reason;
        StatTable own;
        setText("lbplayer", m_backend.playerStats(m_compare, own, reason) && !own.nick.empty() ? own.nick : m_backend.playerName());
        fillBoards();
    }

    void fillBoards()
    {
        std::string rml, description;
        if (m_category >= 0 && m_category < static_cast<int>(m_categories.size()))
            for (const BoardInfo& board : m_categories[m_category].boards)
            {
                const bool picked = board.id == m_board;
                rml += std::string("<div class=\"row") + (picked ? " selected" : "") + "\" onclick=\"lbboard "
                     + std::to_string(board.id) + "\"><span class=\"name\">" + escape(board.name) + "</span></div>";
                if (picked)
                {
                    description = "<p>" + lines(board.description) + "</p>";
                    setText("lbtitle", m_categories[m_category].name + "  " + board.name);
                }
            }
        setRows("lbboards", rml);
        setRows("lbdesc", description);
        fillLeaderboard();
    }

    // Loads the list from m_position. With scrolling on, further pages are added by updateLeaderboard.
    void fillLeaderboard()
    {
        m_boardPage = BoardPage();
        m_boardReason.clear();
        if (!m_backend.leaderboard(m_category, m_board, m_position, m_boardPage, m_boardReason))
            m_boardPage.rows.clear();
        else
            m_boardReason.clear();
        m_boardMore = !m_boardPage.rows.empty();
        if (Rml::Element* panel = m_document->GetElementById("leaderboard"))
            panel->SetClass("scrolling", m_backend.leaderboardScroll());
        renderLeaderboard();
        if (Rml::Element* list = m_document->GetElementById("leaders"))
            list->SetScrollTop(0.0f);
        setText("lbtotal", "TOTAL RANKED  " + std::to_string(m_boardPage.total));
        setText("lbupdated", "LAST UPDATED: " + (m_boardPage.updated.empty() ? std::string("-") : m_boardPage.updated));
        setText("lbown", "YOUR POSITION: " + (m_boardPage.ownPosition ? std::to_string(m_boardPage.ownPosition) : std::string("-")));
        fillPlaces();
    }

    std::string boardRow(const BoardRow& row, const std::string& kind)
    {
        std::string rml = "<div class=\"row" + kind + "\" onclick=\"lbrow " + std::to_string(row.pid)
                        + "\"><span class=\"place\">" + std::to_string(row.position) + "</span><span class=\"iconcell\">"
                        + picture(row.flag, "flag") + "</span><span class=\"iconcell\">" + picture(row.rank, "icon")
                        + "</span><span class=\"name\">" + escape(row.nick) + "</span>";
        for (const std::string& value : row.values)
            rml += "<span class=\"num\">" + escape(value) + "</span>";
        return rml + "</div>";
    }

    void renderLeaderboard()
    {
        std::string rml = "<div class=\"row header\"><span class=\"place\">#</span><span class=\"iconcell\"></span>"
                          "<span class=\"iconcell\"></span><span class=\"name\">PLAYER NAME</span>";
        for (const std::string& header : m_boardPage.headers)
            rml += "<span class=\"num\">" + escape(header) + "</span>";
        setRows("lbheader", rml + "</div>");
        rml.clear();
        for (const BoardRow& row : m_boardPage.rows)
            rml += boardRow(row, row.pid == m_boardPage.ownPid ? " local" : row.pid == m_picking ? " selected" : "");
        if (!m_boardReason.empty())
            rml += "<p>" + escape(m_boardReason) + "</p>";
        setRows("leaders", rml);
    }

    // The box under the list: the own row and the row of the player who is compared.
    void fillPlaces()
    {
        std::string rml;
        BoardRow row;
        if (m_backend.leaderboardPlace(m_category, m_board, 0, row))
            rml += boardRow(row, " local");
        if (m_compare && m_backend.leaderboardPlace(m_category, m_board, m_compare, row))
            rml += boardRow(row, "");
        setRows("lbplaces", rml);
    }

    // Near an end of the list the next page is fetched: after the last place, or before the first
    // one (after JUMP TO PLAYER).
    void growLeaderboard()
    {
        Rml::Element* list = m_document->GetElementById("leaders");
        if (!list || m_boardPage.rows.empty() || !m_backend.leaderboardScroll())
            return;
        const float top = list->GetScrollTop();
        const float left = list->GetScrollHeight() - list->GetClientHeight() - top;
        const int first = m_boardPage.rows.front().position, last = m_boardPage.rows.back().position;
        const bool down = m_boardMore && left < 40.0f;
        const bool up = !down && first > 1 && top < 2.0f && m_boardAbove;
        if (!down && !up)
            return;
        BoardPage page;
        std::string reason;
        m_backend.leaderboard(m_category, m_board, down ? last + 1 : (std::max)(1, first - 20), page, reason);
        std::vector<BoardRow> fresh;
        for (const BoardRow& row : page.rows)
            if (down ? row.position > last : row.position < first)
                fresh.push_back(row);
        if (fresh.empty())
        {
            (down ? m_boardMore : m_boardAbove) = false;
            return;
        }
        const float height = list->GetScrollHeight();
        m_boardPage.rows.insert(down ? m_boardPage.rows.end() : m_boardPage.rows.begin(), fresh.begin(), fresh.end());
        renderLeaderboard();
        m_context->Update();
        list->SetScrollTop(down ? top : top + list->GetScrollHeight() - height);
    }

    void leaderboardCommand(const Rml::String& name, int argument)
    {
        if (name == "lbboard")
        {
            m_board = argument;
            m_position = 1;
            fillBoards();
            return;
        }
        if (name == "lbrow")
            m_picking = argument;
        else if (name == "lbfirst")
            m_position = 1;
        else if (name == "lbprev")
            m_position = (std::max)(1, m_position - 20);
        else if (name == "lbnext")
        {
            if (m_boardPage.total && m_position + 20 > m_boardPage.total)
                return;
            m_position += 20;
        }
        else if (name == "lbjump")
        {
            if (!m_boardPage.ownPosition)
                return;
            m_position = (std::max)(1, m_boardPage.ownPosition - 9);
            m_boardAbove = true;
            fillLeaderboard();
            // Show the own row in the middle of the list.
            m_context->Update();
            if (Rml::Element* list = m_document->GetElementById("leaders"))
            {
                Rml::ElementList own;
                list->GetElementsByClassName(own, "local");
                if (!own.empty())
                    own[0]->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Center));
            }
            return;
        }
        if (name == "lbrow")
        {
            renderLeaderboard();
            return;
        }
        m_boardAbove = true;
        fillLeaderboard();
    }

    // The category drop-down has no click command.
    void updateLeaderboard()
    {
        if (!visible("leaderboard"))
            return;
        const std::string value = valueOf(m_document, "lbcategory");
        if (value.empty() || std::atoi(value.c_str()) == m_category)
        {
            growLeaderboard();
            return;
        }
        m_category = std::atoi(value.c_str());
        m_board = 0;
        m_position = 1;
        fillBoards();
    }

    // ---- awards ----

    void fillAwards()
    {
        if (!m_document->GetElementById("awards"))
            return;
        m_awardSet = AwardSet();
        std::string reason;
        const bool answered = m_backend.awards(m_compare, m_awardSet, reason);
        StatTable own;
        std::string ignored;
        setText("awplayer", m_backend.playerStats(m_compare, own, ignored) && !own.nick.empty() ? own.nick
                                                                                              : m_backend.playerName());
        m_latestAt = 0;
        fillLatestAwards();
        if (!answered)
            setRows("awlatest", "<p>" + escape(reason) + "</p>");
        else if (m_awardSet.latest.empty())
            setRows("awlatest", "<p>Play on Battlefield 2 Ranked Servers in order to earn awards.</p>");

        const auto grid = [this](const char* id, const std::vector<AwardEntry>& awards, const char* kind) {
            std::string rml;
            for (size_t i = 0; i < awards.size(); ++i)
                rml += std::string("<button class=\"awardcell\" onclick=\"award ") + kind + " " + std::to_string(i)
                     + "\">" + awardPicture(awards[i]) + "</button>";
            setRows(id, rml);
        };
        grid("awmedals", m_awardSet.medals, "medal");
        grid("awbadges", m_awardSet.badges, "badge");
        grid("awribbons", m_awardSet.ribbons, "ribbon");
        showAward(m_awardSet.latest.empty() ? nullptr : &m_awardSet.latest[0]);
    }

    void fillLatestAwards()
    {
        std::string rml;
        for (size_t i = m_latestAt; i < m_awardSet.latest.size() && i < m_latestAt + 6; ++i)
            rml += "<button class=\"latestcell\" onclick=\"award latest " + std::to_string(i) + "\">"
                 + awardPicture(m_awardSet.latest[i]) + "<span>" + escape(m_awardSet.latest[i].lastDate) + "</span></button>";
        setRows("awlatest", rml);
    }

    void showAward(const AwardEntry* award)
    {
        if (!award)
        {
            setRows("awselected", "");
            setRows("awdesc", "");
            return;
        }
        std::string name = escape(award->name);
        if (award->owned && award->type == 0 && award->level > 1)
            name += " x" + std::to_string(award->level);
        std::string rml = "<span class=\"line strong\">" + name + "</span><div class=\"bigaward\">" + awardPicture(*award)
                        + "</div>";
        if (award->owned)
            rml += "<span class=\"line\">LAST AWARDED  " + escape(award->lastDate) + "</span><span class=\"line\">FIRST AWARDED  "
                 + escape(award->firstDate) + "</span>";
        setRows("awselected", rml);
        setRows("awdesc", "<p>" + lines(award->description) + "</p>");
    }

    void awardCommand(const Rml::String& argument)
    {
        const size_t space = argument.find(' ');
        const Rml::String kind = argument.substr(0, space);
        const size_t index = space == Rml::String::npos ? 0 : static_cast<size_t>(std::atoi(argument.c_str() + space));
        const std::vector<AwardEntry>& list = kind == "medal" ? m_awardSet.medals : kind == "badge" ? m_awardSet.badges
                                            : kind == "ribbon" ? m_awardSet.ribbons : m_awardSet.latest;
        if (index < list.size())
            showAward(&list[index]);
    }

    // COMPARE searches for another account. The arrows beside the player name then go between the own
    // account and the compared ones, and all four pages show that player.
    void compareBox(bool show)
    {
        Rml::Element* box = m_document->GetElementById("comparebox");
        if (!box)
            return;
        box->SetClass("show", show);
        box->SetClass("found", false);
        m_found.clear();
        m_foundPick = 0;
        setRows("cmpresults", "");
        setText("cmplabel", "Enter profilename to search for:");
    }

    void compareSearch()
    {
        const std::string name = valueOf(m_document, "cmpname");
        Rml::Element* box = m_document->GetElementById("comparebox");
        if (!box || name.empty())
            return;
        m_found.clear();
        m_foundPick = 0;
        std::string reason;
        if (!m_backend.searchPlayers(latin1(name), m_found, reason))
        {
            setRows("cmpresults", "<p>" + escape(reason) + "</p>");
            return;
        }
        if (m_found.size() > 20)
            m_found.resize(20);
        box->SetClass("found", true);
        setText("cmplabel", "Profile name tried:");
        fillFound();
    }

    void fillFound()
    {
        std::string rml = "<p>" + std::string(m_found.empty() ? "No matches found" : "Top 20 matches found") + "</p>"
                          "<div class=\"row header\"><span class=\"place\">#</span><span class=\"name\">PLAYER NAME</span></div>";
        for (size_t i = 0; i < m_found.size(); ++i)
            rml += std::string("<button class=\"row") + (m_found[i].id == m_foundPick ? " selected" : "")
                 + "\" onclick=\"comparepick " + std::to_string(m_found[i].id) + "\"><span class=\"place\">"
                 + std::to_string(i + 1) + "</span><span class=\"name\">"
                 + escape(m_found[i].columns.empty() ? std::string() : m_found[i].columns[0]) + "</span></button>";
        setRows("cmpresults", rml);
    }

    void compareAdd()
    {
        if (!m_foundPick)
            return;
        const auto at = std::find(m_compared.begin(), m_compared.end(), m_foundPick);
        m_view = static_cast<int>(at - m_compared.begin()) + 1;
        if (at == m_compared.end())
            m_compared.push_back(m_foundPick);
        compareBox(false);
        showCompared();
    }

    // step: -1 or 1 through the own account (0) and the compared ones; 0: back to the own one.
    void compareStep(int step)
    {
        const int count = static_cast<int>(m_compared.size()) + 1;
        m_view = step ? (m_view + step + count) % count : 0;
        showCompared();
    }

    void showCompared()
    {
        m_compare = m_view ? m_compared[m_view - 1] : 0;
        m_document->SetClass("comparing", m_compare != 0);
        m_document->SetClass("hascompared", !m_compared.empty());
        if (visible("unlocks"))
            openKitPage();
        if (visible("statistics"))
            fillStats();
        if (visible("awards"))
            fillAwards();
        if (visible("leaderboard"))
            openLeaderboard();
    }

    // The list filters work on the rows that are already here.
    // The engine side delivers players first; a clicked column header overrides that. The selection
    // follows its server.
    void sortServers()
    {
        if (!m_sort.empty())
        {
            std::stable_sort(m_servers.begin(), m_servers.end(), [this](const ServerRow& a, const ServerRow& b) {
                const ServerRow& x = m_sortDescending ? b : a;
                const ServerRow& y = m_sortDescending ? a : b;
                if (m_sort == "name") return x.name < y.name;
                if (m_sort == "map") return x.map < y.map;
                if (m_sort == "mode") return x.mode < y.mode;
                if (m_sort == "players") return x.players < y.players;
                return x.ping < y.ping;
            });
        }
        m_selected = -1;
        for (size_t i = 0; i < m_servers.size(); ++i)
            if (m_servers[i].address == m_selectedAddress && m_servers[i].queryPort == m_selectedPort)
                m_selected = static_cast<int>(i);
    }

    bool serverShown(const ServerRow& server) const
    {
        const auto on = [this](const char* name) { return m_required.count(name) != 0; };
        if (on("notfull") && server.maxPlayers > 0 && server.players >= server.maxPlayers)
            return false;
        if (on("populated") && server.players == 0)
            return false;
        if (on("nopassword") && server.password)
            return false;
        if (on("favourites") && !server.favourite)
            return false;
        if (on("novehicles") && !server.noVehicles)
            return false;
        if (on("no-punkbuster") && server.punkbuster)
            return false;
        if ((on("no-size16") && server.mapSize == 16) || (on("no-size32") && server.mapSize == 32)
            || (on("no-size64") && server.mapSize == 64))
            return false;
        // "Only" filters, as the retail menu's check boxes.
        static const std::pair<const char*, bool ServerRow::*> kRequired[] = {
            { "ranked", &ServerRow::ranked }, { "voip", &ServerRow::voip }, { "autorecord", &ServerRow::autoRecord },
            { "sameversion", &ServerRow::sameVersion }, { "samemod", &ServerRow::sameMod } };
        for (const auto& filter : kRequired)
            if (on(filter.first) && !(server.*filter.second))
                return false;
        if ((m_maxPing > 0 && server.ping > m_maxPing) || (m_minPlayers > 0 && server.players < m_minPlayers))
            return false;
        if (!m_modeFilter.empty() && server.mode != m_modeFilter)
            return false;
        const auto lower = [](std::string text) {
            for (char& c : text)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        };
        if (!m_search.empty() && lower(server.name).find(lower(m_search)) == std::string::npos)
            return false;
        return m_mapFilter.empty() || lower(server.map).find(lower(m_mapFilter)) != std::string::npos;
    }

    void applyFilters(Rml::ElementDocument* document)
    {
        m_required.clear();
        for (const char* name : { "ranked", "autorecord", "voip", "nopassword", "sameversion", "populated", "notfull",
                                  "samemod", "novehicles" })
            if (checked(document, (std::string("f-") + name).c_str()))
                m_required.insert(name);
        // These are on from the start; taking the mark away hides such servers.
        for (const char* name : { "punkbuster", "size16", "size32", "size64" })
            if (!checked(document, (std::string("f-") + name).c_str()))
                m_required.insert(std::string("no-") + name);
    }

    void fillServers()
    {
        Rml::Element* list = m_document->GetElementById("servers");
        if (!list)
            return;
        Rml::String rml;
        m_shown = 0;
        for (size_t i = 0; i < m_servers.size() && m_shown < 200; ++i)
        {
            const ServerRow& server = m_servers[i];
            if (!m_document->IsClassSet("b-lan") && !serverShown(server))
                continue;
            ++m_shown;
            rml += static_cast<int>(i) == m_selected ? "<button class=\"row selected\"" : "<button class=\"row\"";
            rml += " onclick=\"select " + std::to_string(i) + "\">";
            rml += std::string("<span class=\"star\">") + (server.favourite ? "*" : "") + "</span>";
            rml += "<span class=\"name\">" + Rml::StringUtilities::EncodeRml(server.name)
                 + (server.password ? " (password)" : "") + "</span>";
            rml += "<span class=\"ping\">" + std::to_string(server.ping) + "</span>";
            rml += "<span class=\"num\">" + std::to_string(server.players) + "/"
                 + std::to_string(server.maxPlayers) + "</span>";
            rml += "<span class=\"map\">" + Rml::StringUtilities::EncodeRml(server.map) + "</span>";
            rml += "<span class=\"mode\">" + Rml::StringUtilities::EncodeRml(server.mode == "gpm_cq" ? std::string("Conquest")
                 : server.mode == "gpm_coop" ? std::string("Co-op") : server.mode) + "</span></button>";
        }
        list->SetInnerRML(rml);
    }

    // The panel under the list: the answer of the selected server, and the favourite button.
    void fillDetails(bool ask)
    {
        Rml::Element* box = m_document->GetElementById("details");
        if (!box)
            return;
        if (m_selected < 0 || m_selected >= static_cast<int>(m_servers.size()))
        {
            box->SetInnerRML("");
            setRows("servermap", "");
            setRows("players1", "<p>No server selected</p>");
            setRows("players2", "");
            setText("detailteam1", "");
            setText("detailteam2", "");
            return;
        }
        const ServerRow& server = m_servers[m_selected];
        if (ask)
        {
            m_detailLines.clear();
            m_detailPlayers.clear();
            m_detailPicture.clear();
            m_detailAnswered = m_backend.serverDetails(server, m_detailLines, m_detailPlayers, m_detailPicture);
        }
        Rml::String rml = std::string("<div class=\"tools\"><button onclick=\"favourite\">")
            + (server.favourite ? "Remove from favourites" : "Add to favourites") + "</button></div>";
        if (!m_detailAnswered)
            rml += "<p>The server does not answer.</p>";
        for (const StatLine& line : m_detailLines)
            rml += "<div class=\"row\"><span class=\"key\">" + Rml::StringUtilities::EncodeRml(line.label)
                 + "</span><span class=\"name\">" + Rml::StringUtilities::EncodeRml(line.value) + "</span></div>";
        setRows("servermap", picture(m_detailPicture, "map"));
        std::string teams[2], rows[2];
        for (const std::vector<std::string>& player : m_detailPlayers)
        {
            if (player.size() < 4)
                continue;
            if (teams[0].empty())
                teams[0] = player[1];
            const int t = player[1] == teams[0] ? 0 : 1;
            teams[t] = player[1];
            rows[t] += "<div class=\"row\"><span class=\"name\">" + Rml::StringUtilities::EncodeRml(player[0])
                     + "</span><span class=\"num\">" + Rml::StringUtilities::EncodeRml(player[2])
                     + "</span><span class=\"num\">" + Rml::StringUtilities::EncodeRml(player[3]) + "</span></div>";
        }
        setText("detailteam1", teams[0]);
        setText("detailteam2", teams[1]);
        setRows("players1", rows[0]);
        setRows("players2", rows[1]);
        box->SetInnerRML(rml);
    }

    bool panelCommand(Rml::ElementDocument* document, const Rml::String& name, const Rml::String& argument)
    {
        if (name == "apply" || name == "revert")
        {
            Rml::Element* panel = document->GetElementById(argument);
            if (!panel)
                return true;
            if (name == "apply")
                applySettings(document, panel);
            else
                openPanel(panel);
        }
        else if (name == "preset")
        {
            m_backend.videoPreset(std::atoi(argument.c_str()));
            if (Rml::Element* panel = document->GetElementById("video"))
                loadSettings(panel);               // shown, not yet applied: Apply writes it
        }
        else if (name == "controlmap")
        {
            if (Rml::Element* panel = document->GetElementById("controls"))
            {
                storeChanged(panel);               // keep what was set for the map that is left
                m_backend.storeSetting("controls.map", argument);
                markControlMap(panel, argument);
                loadSettings(panel);
                fillBindings();
            }
        }
        else if (name == "browse")
        {
            for (const char* list : { "internet", "lan", "favourites", "history" })
                document->SetClass(std::string("b-") + (std::string(list) == "internet" ? "inet" : list), argument == list);
            m_servers.clear();
            m_selected = -1;
            m_revision = -1;
            fillServers();
            fillDetails(false);
            m_backend.browse(argument == "internet" ? std::string("inet") : std::string(argument));
            lowerTab(document, argument == "lan" ? "players" : "filters");
            m_browsingStarted = true;
            setText("listtitle", argument == "lan" ? "LOCAL SERVERS" : argument == "favourites" ? "FAVORITE SERVERS"
                                 : argument == "history" ? "SERVER HISTORY" : "INTERNET SERVERS");
        }
        else if (name == "refresh")
        {
            const char* list = document->IsClassSet("b-lan") ? "lan" : document->IsClassSet("b-favourites") ? "favourites"
                             : document->IsClassSet("b-history") ? "history" : "internet";
            panelCommand(document, "browse", list);
        }
        else if (name == "applyfilters")
        {
            applyFilters(document);
            fillServers();
        }
        else if (name == "lowertab")
            lowerTab(document, argument);
        else if (name == "rent")
            popup("RENT SERVER", "To rent a Battlefield 2 server, click YES. This will close Battlefield 2 and open "
                                 "the server rental website.", "yesno");
        else if (name == "rentyes")
        {
            m_backend.log("modern menu: rent server: there is no rental website in this version");
            showBox("popup", false);
        }
        else if (name == "pickmod")
        {
            m_mod = std::atoi(argument.c_str());
            fillMods();
        }
        else if (name == "availmap" || name == "chosenmap" || name == "addmap" || name == "removemap"
                 || name == "mapup" || name == "mapdown")
            rotationCommand(document, name, std::atoi(argument.c_str()));
        else if (name == "mictest")
        {
            m_micTest = m_backend.micTest(!m_micTest);
            setText("mictest", m_micTest ? "STOP MICROPHONE TEST" : "START MICROPHONE TEST");
            showMeter(m_micTest);
        }
        else if (name == "popupclose")
            showBox("popup", false);
        else if (name == "connectbox")
        {
            showBox("connectbox", argument == "show");
            if (argument == "show")
                setValue(document->GetElementById("connectbox"), "port", "16567");
        }
        else if (name == "passwordbox")
            showBox("passwordbox", argument == "show");
        else if (name == "joinpassword")
        {
            showBox("passwordbox", false);
            if (m_selected >= 0 && m_selected < static_cast<int>(m_servers.size()))
                m_backend.joinListed(m_servers[m_selected], valueOf(document, "password"));
        }
        else if (name == "punkbuster")
            popup("PUNKBUSTER", "PunkBuster is not part of this version.");
        else if (name == "forgot")
            message("Password recovery is not part of this version. Use the web page of the statistics server.");
        else if (name == "accounttab")
            accountTab(document, argument);
        else if (name == "pickaccount")
        {
            m_account = std::atoi(argument.c_str());
            for (const ProfileRow& profile : m_backend.profiles())
                if (Rml::Element* row = document->GetElementById("acc" + std::to_string(profile.index)))
                    row->SetClass("selected", profile.index == m_account);
        }
        else if (name == "deletepicked")
        {
            if (m_account < 0)
                message("Choose an account.");
            else if (!m_backend.deleteProfile(m_account))
                message("The profile could not be deleted.");
            fillAccounts();
            fillProfiles();
        }
        else if (name == "createoffline")
        {
            const std::string profile = valueOf(document, "spnick");
            if (profile.empty())
                message("Write a nick first.");
            else if (m_backend.createProfile(profile))
            {
                accountTab(document, "manage");
                fillProfiles();
            }
            else
                message("The profile could not be created.");
        }
        else if (name == "army" || name == "kit" || name == "weapon" || name == "unlockweapon")
        {
            int& value = name == "army" ? m_army : name == "kit" ? m_kit : name == "weapon" ? m_weapon : m_unlockIndex;
            value += std::atoi(argument.c_str());
            if (name == "army" || name == "kit")
                m_weapon = m_unlockIndex = 0;
            fillKit();
        }
        else if (name == "reset")
        {
            Rml::Element* panel = document->GetElementById(argument);
            if (!panel)
                return true;
            m_backend.resetSettings(panel->GetAttribute<Rml::String>("settings", ""));
            openPanel(panel);
            message("Back to the defaults.");
        }
        else if (name == "pickmap")
            pickMap(std::atoi(argument.c_str()));
        else if (name == "startbattle")
        {
            const float skill = checked(document, "skill-expert") ? 1.0f
                              : checked(document, "skill-veteran") ? 0.6f : 0.0f;
            message(m_battleMap < 0 ? std::string("Choose a map.")
                : m_backend.startBattle(m_battleMaps[m_battleMap].path, skill));
        }
        else if (name == "resulttab")
        {
            for (const char* tab : { "list", "players", "scores" })
                document->SetClass(std::string("tab-") + tab, argument == tab);
        }
        else if (name == "overall")
        {
            const std::string quality = valueOf(document, "overall");
            // The control reports one choice more than once.
            if (quality != m_overall && !(m_overall = quality).empty())
                panelCommand(document, "preset", quality);
        }
        else if (name == "select")
        {
            m_selected = std::atoi(argument.c_str());
            if (m_selected >= 0 && m_selected < static_cast<int>(m_servers.size()))
            {
                m_selectedAddress = m_servers[m_selected].address;
                m_selectedPort = m_servers[m_selected].queryPort;
            }
            fillServers();
            fillDetails(true);
        }
        else if (name == "compare")
            compareBox(true);
        else if (name == "compareclose")
            compareBox(false);
        else if (name == "comparesearch")
            compareSearch();
        else if (name == "comparepick")
        {
            m_foundPick = std::atoi(argument.c_str());
            fillFound();
        }
        else if (name == "compareadd")
            compareAdd();
        else if (name == "compared")
            compareStep(std::atoi(argument.c_str()));
        else if (name == "statlines")
        {
            m_tabLines = argument;
            fillStatTabs();
        }
        else if (name == "statupper")
        {
            m_tabUpper = argument;
            fillStatTabs();
        }
        else if (name == "statlower")
        {
            m_tabLower = argument;
            fillStatTabs();
        }
        else if (name.compare(0, 2, "lb") == 0)
            leaderboardCommand(name, std::atoi(argument.c_str()));
        else if (name == "award")
            awardCommand(argument);
        else if (name == "latest")
        {
            const int next = static_cast<int>(m_latestAt) + 6 * std::atoi(argument.c_str());
            if (next >= 0 && next < static_cast<int>(m_awardSet.latest.size()))
            {
                m_latestAt = static_cast<size_t>(next);
                fillLatestAwards();
            }
        }
        else if (name == "favourite")
        {
            if (m_selected >= 0 && m_selected < static_cast<int>(m_servers.size()))
            {
                m_backend.setFavourite(m_servers[m_selected], !m_servers[m_selected].favourite);
                m_servers[m_selected].favourite = !m_servers[m_selected].favourite;
                m_revision = -1;                   // the favourites list itself may change
                fillServers();
                fillDetails(false);
            }
        }
        else if (name == "sort")
        {
            // A second click on the same column turns the order around.
            m_sortDescending = m_sort == argument ? !m_sortDescending : argument == "players";
            m_sort = argument;
            Rml::ElementList buttons;
            document->GetElementsByClassName(buttons, "sort");
            for (Rml::Element* button : buttons)
            {
                const bool mine = button->GetAttribute<Rml::String>("onclick", "") == "sort " + argument;
                button->SetClass("down", m_sortDescending && mine);
                button->SetClass("active", mine);
            }
            sortServers();
            fillServers();
        }
        else if (name == "joinselected")
        {
            if (m_selected >= 0 && m_selected < static_cast<int>(m_servers.size()))
            {
                if (m_servers[m_selected].password)
                {
                    setValue(document->GetElementById("passwordbox"), "password", "");
                    showBox("passwordbox", true);
                }
                else
                    m_backend.joinListed(m_servers[m_selected], std::string());
            }
        }
        else if (name == "pick")
        {
            // A click chooses the profile and fills in its saved password; a second one logs in.
            const int index = std::atoi(argument.c_str());
            if (index == m_picked)
                loginPicked(document);
            else
                pickProfile(document, index);
        }
        else if (name == "login")
            loginPicked(document);
        else if (name == "create")
        {
            const std::string profile = valueOf(document, "profilename");
            if (!profile.empty())
                m_backend.createProfile(profile);
            fillProfiles();
        }
        else if (name == "logout")
        {
            m_compared.clear();
            compareStep(0);
            m_backend.logOut();
        }
        else if (name == "deleteprofile")
        {
            if (!m_backend.deleteProfile(std::atoi(argument.c_str())))
                message("The profile could not be deleted.");
            fillProfiles();
        }
        else if (name == "newbie")
            instantBattleFirstTime();
        else if (name == "instant")
            message(m_backend.instantBattle());
        else if (name == "hostgame")
            message(m_backend.createGame(readSetup(document)));
        else if (name == "clearhistory")
        {
            m_backend.clearHistory();
            panelCommand(document, "browse", "history");
        }
        else if (name == "favouriteaddress")
        {
            ServerRow server;
            server.address = valueOf(document, "address");
            const size_t colon = server.address.find(':');
            if (colon != std::string::npos)
                server.address.resize(colon);
            server.name = server.address;
            server.queryPort = 29900;
            if (!server.address.empty())
            {
                m_backend.setFavourite(server, true);
                message("Saved as a favourite.");
                m_revision = -1;
            }
        }
        else
            return listCommand(document, name, argument);
        return true;
    }

    void stopMicTest()
    {
        if (!m_micTest)
            return;
        m_micTest = m_backend.micTest(false);
        setText("mictest", "START MICROPHONE TEST");
        showMeter(m_micTest);
    }

    // The level bar is only there while the test runs.
    void showMeter(bool show)
    {
        if (Rml::Element* fill = m_document->GetElementById("miclevel"))
            fill->GetParentNode()->SetClass("testing", show);
    }

    // The logos follow the sound device: a Creative X-Fi shows its own two.
    void updateAudioLogos()
    {
        if (!visible("audio"))
            return;
        Rml::Element* logo = m_document->GetElementById("logo-xfi");
        if (!logo)
            return;
        logo->GetParentNode()->SetClass("xfi", valueOf(m_document, "provider") == "creative");
        const Rml::Element* eax = m_document->GetElementById("eax");
        const char* opacity = eax && eax->HasAttribute("checked") ? "1" : "0.1";
        for (const char* id : { "logo-eax", "logo-eaxhd" })
            if (Rml::Element* image = m_document->GetElementById(id))
                image->SetProperty("opacity", opacity);
    }

    bool visible(const char* id)
    {
        Rml::Element* element = m_document->GetElementById(id);
        return element && element->IsVisible(true);
    }

    // The game page: crosshair, minimap and HUD bars follow the sliders.
    void updatePreview()
    {
        if (!visible("game"))
            return;
        const auto number = [this](const char* id) { return std::atoi(valueOf(m_document, id).c_str()); };
        // The sliders are transparencies.
        const auto opacity = [&number](const char* id) { return (255 - number(id)) / 255.0f; };
        const auto apply = [this](const char* id, const char* property, const std::string& value) {
            if (Rml::Element* element = m_document->GetElementById(id))
                element->SetProperty(property, value);
        };
        char colour[48];
        std::snprintf(colour, sizeof(colour), "rgba(%d,%d,%d,%d)", number("red"), number("green"), number("blue"),
                      255 - number("tcross"));
        for (const char* id : { "ch0", "ch1", "ch2", "ch3" })
            apply(id, "background-color", colour);
        for (const char* id : { "barl", "barltop", "barr", "barrtop", "mmframe", "mmtickets" })
            apply(id, "opacity", std::to_string(opacity("thud")));
        apply("mmmap", "opacity", std::to_string(opacity("tmap")));
        apply("mmicons", "opacity", std::to_string(opacity("ticons")));

        // "Follows player": the map turns from 12 to 1 o'clock and back.
        bool follows = false;
        if (Rml::Element* radio = m_document->GetElementById("rotate-on"))
            follows = radio->HasAttribute("checked");
        float angle = 0.0f;
        if (follows)
        {
            const float phase = static_cast<float>(GetTickCount64() % 6000) / 3000.0f;    // 0..2
            angle = 30.0f * (phase < 1.0f ? phase : 2.0f - phase);
        }
        char turn[32];
        std::snprintf(turn, sizeof(turn), "rotate(%.1fdeg)", angle);
        apply("mmworld", "transform", turn);
    }

    void updateMicTest()
    {
        if (!m_micTest)
            return;
        if (!visible("audio"))
        {
            stopMicTest();
            return;
        }
        const float level = m_backend.micLevel();
        if (Rml::Element* fill = m_document->GetElementById("miclevel"))
            fill->SetProperty("width", std::to_string(static_cast<int>(level < 0 ? 0 : level > 1 ? 100 : level * 100)) + "%");
    }

    // The black figure over the "2" and its photos, 0..255, as the movie's timeline has it
    // (mainMenu.swf, sprite 563, 30 frames each second): the red figure stands alone, blinks
    // dark a few times, turns black from frame 178, the photos come under it at frame 218, and
    // the black fades away from frame 236 to 270.
    static int creditShade(int frame)
    {
        static const unsigned char kIn[] = {                        // frames 178..217
            12, 24, 36, 48, 59, 69, 80, 90, 100, 110,
            119, 128, 136, 144, 152, 160, 167, 174, 181, 188,
            194, 200, 206, 211, 216, 221, 225, 229, 233, 237,
            240, 243, 245, 248, 250, 251, 253, 254, 0, 255 };
        static const unsigned char kOut[] = {                       // frames 236..270
            241, 227, 214, 201, 189, 177, 165, 154, 143, 133,
            123, 114, 104, 96, 87, 79, 71, 64, 57, 51,
            44, 39, 33, 28, 24, 20, 16, 13, 10, 7,
            5, 3, 2, 1, 0 };
        switch (frame)                                              // single dark frames
        {
        case 125: return 46; case 134: return 46; case 136: return 92; case 138: return 46; case 154: return 46; case 172: return 46; case 174: return 92; case 176: return 46;
        }
        if (frame < 178 || frame > 270)
            return 0;
        if (frame < 218)
            return kIn[frame - 178];
        return frame < 236 ? 255 : kOut[frame - 236];
    }

    // The credits roll upwards, 30 retail pixels each second, and start again at the end.
    void updateCredits()
    {
        Rml::Element* list = m_document->GetElementById("creditlist");
        if (!list || !list->IsVisible(true))
        {
            m_creditStart = 0;
            return;
        }
        if (!m_creditStart)
            m_creditStart = GetTickCount64();
        updateCreditFigure(static_cast<int>((GetTickCount64() - m_creditStart) * 30 / 1000) + 1);
        // The engine's scroller (SwiffRender creditsRainUpdate): one row of 20 px for every line, empty
        // ones too; the first row starts at stage y 768 (the window is y 118..668) and every row moves
        // up by setScrollSpeed 1200 twips = 60 px each second. Rows are whole pixels.
        if (m_creditRows == 0)
            return;
        const float loop = 20.0f * m_creditRows;
        const float moved = std::fmod((GetTickCount64() - m_creditStart) * 0.060f, loop);
        list->SetScrollTop(std::floor(moved) * m_context->GetDensityIndependentPixelRatio());
    }

    static const int kCreditTail = 40;
    int m_creditRows = 0;

    void updateCreditFigure(int frame)
    {
        if (Rml::Element* shade = m_document->GetElementById("figureshade"))
            shade->SetProperty("opacity", std::to_string(creditShade(frame) / 255.0f));
        for (int slot = 0; slot < 6; ++slot)
            if (Rml::Element* photo = m_document->GetElementById("photo" + std::to_string(slot)))
                photo->SetProperty("visibility", frame >= 218 ? "visible" : "hidden");
        const ULONGLONG now = GetTickCount64();
        if (frame < 218)
            m_creditPhoto = now;
        else if (now - m_creditPhoto >= static_cast<ULONGLONG>(m_backend.creditsPhotoSeconds() * 1000.0f))
        {
            m_creditPhoto = now;
            m_creditSeed = m_creditSeed * 1103515245u + 12345u + static_cast<unsigned>(now);
            // The movie picks round(random * 6): the first place half as often, and sometimes none.
            const int pick = static_cast<int>(((m_creditSeed >> 16) % 12 + 1) / 2);
            if (pick < 6)
                changeCreditPhoto(pick);
        }
    }

    void refreshPanels()
    {
        updatePreview();
        updateAudioLogos();
        updateLeaderboard();
        updateMicTest();
        updateCredits();
        const bool loggedIn = m_backend.loggedIn();
        m_document->SetClass("loggedout", !loggedIn);
        if (loggedIn != m_wasLoggedIn || m_openDefault)
        {
            m_wasLoggedIn = loggedIn;
            m_openDefault = false;
            showPanel(m_document, loggedIn ? "" : "profile", true);   // after login: no tab, no page
            fillProfiles();
        }
        if (m_downloading)
        {
            const std::string status = m_backend.downloadStatus();
            setText("download", status);
            if (status.empty() || status == "The download failed.")
            {
                m_downloading = false;
                fillDemos();
            }
        }
        // The number beside each slider.
        Rml::ElementList readouts;
        m_document->GetElementsByClassName(readouts, "readout");
        for (Rml::Element* readout : readouts)
        {
            auto* source = rmlui_dynamic_cast<Rml::ElementFormControl*>(
                m_document->GetElementById(readout->GetAttribute<Rml::String>("of", "")));
            if (!source)
                continue;
            const double value = std::atof(source->GetValue().c_str()) * readout->GetAttribute<float>("scale", 1.0f);
            char number[32];
            std::snprintf(number, sizeof(number), "%.*f", readout->GetAttribute<int>("digits", 0), value);
            const Rml::String shown = number + readout->GetAttribute<Rml::String>("unit", "");
            if (readout->GetInnerRML() != shown)
                readout->SetInnerRML(shown);
        }
        if (m_document->GetElementById("prefix"))
        {
            const std::string prefix = valueOf(m_document, "prefix");
            if (prefix != m_prefix)
                m_backend.setNamePrefix(m_prefix = prefix);
        }
        if (!m_browsingStarted)
            return;
        const std::string search = valueOf(m_document, "search");
        const int maxPing = std::atoi(valueOf(m_document, "maxping").c_str());
        const int minPlayers = std::atoi(valueOf(m_document, "minplayers").c_str());
        const std::string mapFilter = valueOf(m_document, "mapfilter"), modeFilter = valueOf(m_document, "modefilter");
        if (search != m_search || maxPing != m_maxPing || minPlayers != m_minPlayers || mapFilter != m_mapFilter
            || modeFilter != m_modeFilter)
        {
            m_minPlayers = minPlayers;
            m_mapFilter = mapFilter;
            m_modeFilter = modeFilter;
            m_search = search;
            m_maxPing = maxPing;
            fillServers();
        }
        setText("browsing", m_backend.browsing() ? std::string("...") : std::to_string(m_shown));
        const ULONGLONG now = GetTickCount64();
        const ULONGLONG wait = m_backend.serversPending() ? 0 : 500;
        if (now - m_lastServers >= wait && m_backend.serverList(m_servers, m_revision))
        {
            m_lastServers = now;
            sortServers();
            // The rows move while results arrive: the selection follows its server.
            m_selected = -1;
            for (size_t i = 0; i < m_servers.size(); ++i)
                if (m_servers[i].address == m_selectedAddress && m_servers[i].queryPort == m_selectedPort)
                    m_selected = static_cast<int>(i);
            fillServers();
        }
    }

    // The pages use three families: the typefaces of the retail menu, from the game's own movie,
    // and Arial under the same name when the movie cannot be read.
    bool loadMenuFonts(const std::string& windowsFonts)
    {
        std::string movie;
        if (!m_backend.readGameFile("Menu/External/FlashMenu/mainMenu.swf", movie))
            movie.clear();
        static const struct
        {
            const char* family;
            const char* typeface;
            const char* fallback;
        } faces[] = { { "bf2-text", "Helvetica Condensed", "arial.ttf" },
            { "bf2-bold", "TradeGothic LT BdCondTwenty", "arialbd.ttf" },
            { "bf2-dynamic", "Helvetica", "arial.ttf" } };
        bool any = false;
        for (int i = 0; i < 3; ++i)
        {
            // RmlUi reads the data until it is shut down.
            std::vector<std::uint8_t>& data = m_fontData[i];
            if (!openbf2::modernmenu::buildMovieFont(movie, faces[i].typeface, data))
            {
                m_backend.log(std::string("modern menu: no ") + faces[i].typeface + " in mainMenu.swf");
                std::FILE* file = nullptr;
                if (fopen_s(&file, (windowsFonts + faces[i].fallback).c_str(), "rb") || !file)
                    continue;
                data.clear();
                std::uint8_t block[65536];
                for (size_t n; (n = std::fread(block, 1, sizeof block, file)) != 0;)
                    data.insert(data.end(), block, block + n);
                std::fclose(file);
            }
            any |= Rml::LoadFontFace(Rml::Span<const Rml::byte>(data.data(), data.size()), faces[i].family,
                Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal);
        }
        return any;
    }

    bool loadFonts()
    {
        char windows[MAX_PATH] = {};
        GetWindowsDirectoryA(windows, MAX_PATH);
        const std::string fonts = std::string(windows) + "/Fonts/";
        bool any = loadMenuFonts(fonts);
        Rml::LoadFontFace(fonts + "segoeui.ttf");
        Rml::LoadFontFace(fonts + "segoeuib.ttf");
        Rml::LoadFontFace(fonts + "seguisb.ttf");
        // Fonts that the page set brings along.
        for (const std::string& dir : m_pages)
        {
            WIN32_FIND_DATAA found;
            HANDLE search = FindFirstFileA((dir + "/fonts/*.ttf").c_str(), &found);
            if (search == INVALID_HANDLE_VALUE)
                continue;
            do
                any |= Rml::LoadFontFace(dir + "/fonts/" + found.cFileName);
            while (FindNextFileA(search, &found));
            FindClose(search);
        }
        if (!any)
            m_backend.log("modern menu: no font could be loaded");
        return any;
    }

    void reloadIfChanged()
    {
        const ULONGLONG now = GetTickCount64();
        if (now - m_lastCheck >= 1000)
        {
            m_lastCheck = now;
            const unsigned long long newest = newestWriteTime(m_pages);
            if (newest != m_newest)
            {
                m_newest = newest;
                m_reload = true;
            }
        }
        if (!m_reload)
            return;
        m_reload = false;
        m_context->UnloadAllDocuments();
        m_context->Update();
        Rml::Factory::ClearStyleSheetCache();
        Rml::Factory::ClearTemplateCache();
        m_document = nullptr;
        m_failedPages = 0;
        m_sounds.forget();
        openVideoFile();
    }

    // background.mp4 or background.wmv in the page folder replaces the retail menu movie.
    void openVideoFile()
    {
        m_file.close();
        for (const std::string& dir : m_pages)
            for (const char* name : { "/background.mp4", "/background.wmv" })
            {
                const std::string file = dir + name;
                if (GetFileAttributesA(file.c_str()) == INVALID_FILE_ATTRIBUTES)
                    continue;
                if (m_file.open(file))
                    return;
                m_backend.log("modern menu: " + file + ": " + m_file.error());
            }
    }

    bool show(Page page)
    {
        if (m_document && page == m_page)
            return true;
        const unsigned bit = 1u << static_cast<unsigned>(page);
        if (m_failedPages & bit)
            return false;                       // wait for a file change before trying again
        if (m_document)
        {
            m_context->UnloadDocument(m_document);
            m_document = nullptr;
        }
        const std::string file = std::string("page:") + (page == Page::MainMenu ? "/mainmenu.rml"
                                           : page == Page::Loading ? "/loading.rml" : "/endofround.rml");
        m_document = m_context->LoadDocument(file);
        if (!m_document)
        {
            m_failedPages |= bit;
            m_backend.log("modern menu: cannot load " + file);
            return false;
        }
        m_document->AddEventListener(Rml::EventId::Mouseover, &m_sounds);
        m_document->AddEventListener(Rml::EventId::Click, &m_sounds);
        m_sounds.forget();
        m_document->Show();
        m_page = page;
        m_resultFilled = false;
        m_browsingStarted = false;
        m_wasLoggedIn = true;
        m_openDefault = page == Page::MainMenu;
        return true;
    }

    // Sets the text of an element by id; only touches the document when the text changed.
    void setText(const char* id, const std::string& text)
    {
        Rml::Element* element = m_document->GetElementById(id);
        if (!element)
            return;
        const Rml::String encoded = Rml::StringUtilities::EncodeRml(text);
        if (element->GetInnerRML() != encoded)
            element->SetInnerRML(encoded);
    }

    // The scores are fixed when the round ends, so the page is filled once.
    void fillResult()
    {
        const RoundResult result = m_backend.roundResult();
        const bool hasWinner = result.winner == 1 || result.winner == 2;
        setText("winner", hasWinner ? result.teams[result.winner - 1].name + " wins" : std::string("Draw"));
        setText("map", result.mapName);
        for (int t = 0; t < 2; ++t)
        {
            const std::string id = "team" + std::to_string(t + 1);
            setText((id + "name").c_str(), result.teams[t].name);
            Rml::Element* list = m_document->GetElementById(id);
            if (!list)
                continue;
            Rml::String rml, commander;
            int place = 0;
            for (const RoundPlayer& player : result.teams[t].players)
            {
                std::string row = player.local ? "<div class=\"row local\">" : "<div class=\"row\">";
                row += "<span class=\"rank\">" + std::to_string(++place) + "</span>";
                row += "<span class=\"name\">" + Rml::StringUtilities::EncodeRml(player.name) + "</span>";
                for (const int value : { player.score, player.teamScore, player.kills, player.deaths })
                    row += "<span class=\"num\">" + std::to_string(value) + "</span>";
                row += "</div>";
                if (player.commander)
                    commander = row;
                rml += row;
            }
            list->SetInnerRML(rml);
            setRows(("commander" + std::to_string(t + 1)).c_str(), commander);
        }
        setText("resultmode", result.mode == "gpm_coop" ? std::string("Co-op")
                              : result.mode == "gpm_cq" ? std::string("Conquest") : result.mode);
        std::string top;
        for (size_t i = 0; i < result.topPlayers.size(); ++i)
        {
            const RoundTopPlayer& player = result.topPlayers[i];
            top += "<div class=\"row\"><span class=\"rank\">" + std::to_string(i + 1) + "</span><span class=\"name\">"
                 + escape(player.name) + "</span>";
            for (const int value : { player.combat, player.teamwork, player.command })
                top += "<span class=\"num\">" + std::to_string(value) + "</span>";
            top += "</div>";
        }
        setRows("topplayers", top);
        static const char* const kits[7] = { "Anti-tank", "Assault", "Engineer", "Medic", "Spec Ops", "Support", "Sniper" };
        static const char* const vehicles[7] = { "Armor", "Jet", "Air defense", "Helicopter", "Transport", "Artillery",
            "Ground defense" };
        const auto leaders = [this](const char* id, const char* const* classes, const RoundLeader* best) {
            std::string rows;
            for (int i = 0; i < 7; ++i)
                rows += std::string("<div class=\"row\"><span class=\"name\">") + classes[i] + "</span><span class=\"name\">"
                      + escape(best[i].name.empty() ? std::string("-") : best[i].name) + "</span><span class=\"num\">"
                      + std::to_string(best[i].score) + "</span></div>";
            setRows(id, rows);
        };
        leaders("kitleaders", kits, result.kitLeaders);
        leaders("vehicleleaders", vehicles, result.vehicleLeaders);
        m_resultFilled = true;
    }

    void fillLoadingInfo()
    {
        const LoadingInfo info = m_backend.loadingInfo();
        const std::string key = info.map + '|' + info.mode + '|' + info.welcome;
        if (key == m_loadingKey)
            return;
        m_loadingKey = key;
        setText("mapname", info.map);
        setText("mapmode", info.mode);
        setText("mapdesc", info.description);
        setText("welcome", info.welcome);
        setRows("mapimage", picture(info.image, "map"));
    }

    void refresh(Page page)
    {
        if (page == Page::EndOfRound)
        {
            if (!m_resultFilled)
                fillResult();
            return;
        }
        if (page == Page::Loading)
        {
            float progress = m_backend.loadingProgress();
            progress = progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
            char percent[16];
            std::snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(progress * 100.0f));
            setText("percent", percent);
            setText("file", m_backend.loadingFile());
            setText("server", m_backend.serverName());
            if (Rml::Element* fill = m_document->GetElementById("bar_fill"))
                fill->SetProperty("width", percent);
            const bool ready = m_backend.canJoinGame();
            m_document->SetClass("ready", ready);
            if (ready && !m_autoJoined && m_backend.autoReady())
                m_backend.joinGame();
            m_autoJoined = ready;
            fillLoadingInfo();
            return;
        }

        refreshPanels();
        m_document->SetClass("ingame", m_backend.isGameRunning());
        if (m_document->GetElementById("setup-available"))
            fillMaps(m_document);
        setText("player", m_backend.playerName());
        std::string note;
        if (m_backend.popMessage(note))
            message(note);
        setText("version", m_backend.version());
    }

    void join(Rml::ElementDocument* document)
    {
        auto* input = rmlui_dynamic_cast<Rml::ElementFormControl*>(document->GetElementById("address"));
        if (!input)
            return;
        std::string address = input->GetValue();
        const std::string typed = valueOf(document, "port");
        int port = typed.empty() ? 16567 : std::atoi(typed.c_str());
        const size_t colon = address.find(':');
        if (colon != std::string::npos)
        {
            port = std::atoi(address.c_str() + colon + 1);
            address.resize(colon);
        }
        if (!address.empty() && port > 0 && port < 65536)
        {
            showBox("connectbox", false);
            m_backend.joinServer(address, port, valueOf(document, "joinpassword"));
        }
    }

    // show <id>: makes one panel visible and hides the other elements with class "panel".
    void showPanel(Rml::ElementDocument* document, const Rml::String& id, bool keepOpen = false)
    {
        Rml::ElementList panels;
        document->GetElementsByClassName(panels, "panel");
        for (Rml::Element* panel : panels)
        {
            const bool open = panel->GetId() == id && (keepOpen || !panel->IsClassSet("open"));
            panel->SetClass("open", open);
            document->SetClass("p-" + panel->GetId(), open);
            if (open)
                openPanel(panel);
        }
    }

    Backend&                 m_backend;
    std::vector<std::string> m_pages;               // loose page folders, first wins; empty with zipOnly
    PageFiles                m_files;
    SystemInterface          m_system;
    RendererD3D9             m_renderer;
    CommandListenerInstancer m_instancer;
    SoundListener            m_sounds;
    VideoFile                m_file;
    Rml::Context*            m_context = nullptr;
    Rml::ElementDocument*    m_document = nullptr;
    Page                     m_page = Page::MainMenu;
    HWND                     m_window = nullptr;
    int                      m_width = 0;
    int                      m_height = 0;
    int                      m_x = 0;
    int                      m_y = 0;
    int                      m_screenWidth = 0;
    int                      m_screenHeight = 0;
    bool                     m_openDefault = false;
    unsigned long long       m_newest = 0;
    ULONGLONG                m_lastCheck = 0;
    unsigned                 m_failedPages = 0;
    bool                     m_initialised = false;
    bool                     m_reload = false;
    bool                     m_resultFilled = false;
    bool                     m_autoJoined = false;
    std::string              m_loadingKey;
    std::string              m_mapKey;
    std::vector<MapChoice>   m_maps;
    std::vector<ServerRow>   m_servers;
    std::set<std::string>    m_required;               // the "only" filters that are on
    std::string              m_sort;                   // empty: as delivered
    bool                     m_sortDescending = false;
    int                      m_selected = -1;
    std::string              m_selectedAddress;
    int                      m_selectedPort = 0;
    long long                m_revision = -1;
    ULONGLONG                m_lastServers = 0;
    bool                     m_browsingStarted = false;
    std::string              m_search;
    int                      m_maxPing = 0;
    int                      m_shown = 0;
    int                      m_minPlayers = 0;
    std::string              m_mapFilter;
    std::string              m_modeFilter;
    std::string              m_prefix;                  // the name prefix on the login page
    int                      m_account = -1;            // the profile chosen on the account page
    std::vector<MapChoice>   m_battleMaps;              // the maps of the singleplayer page
    int                      m_battleMap = -1;
    std::vector<Army>        m_armies;                  // the kit page
    StatTable                m_kitStats;
    std::vector<ListItem>    m_unlockRows;
    int                      m_unlocksAvailable = 0;
    std::string              m_unlockReason;
    int                      m_army = 0, m_kit = 0, m_weapon = 0, m_unlockIndex = 0;
    bool                     m_detailAnswered = false;
    std::vector<StatLine>    m_detailLines;
    std::vector<std::vector<std::string>> m_detailPlayers;
    std::string              m_detailPicture;
    std::vector<std::uint8_t> m_fontData[3];
    int m_picked = -1;                                  // the profile chosen on the login page
    std::string m_overall;                              // the preset last chosen
    int                      m_mod = -1;                // the custom game chosen
    bool                     m_micTest = false;
    ULONGLONG                m_creditStart = 0;         // tick of the first frame of the credits
    ULONGLONG                m_creditPhoto = 0;         // tick of the last change of a photo
    unsigned                 m_creditSeed = 1;
    int                      m_compare = 0;             // the player shown instead of the own, or 0
    std::vector<int>         m_compared;                // the players added by COMPARE
    int                      m_view = 0;                // 0: own account, else m_compared[m_view - 1]
    std::vector<ListItem>    m_found;                   // the last player search
    int                      m_foundPick = 0;
    long                     m_loggedClient = 0;        // window and back buffer height last logged
    int                      m_loggedScreen = 0;
    int                      m_picking = 0;             // the player clicked on a leaderboard
    StatTable                m_stats;
    std::string              m_tabLines = "teamwork", m_tabUpper = "played", m_tabLower = "weapons";
    std::vector<BoardCategory> m_categories;
    int                      m_category = 0, m_board = 0, m_position = 1;
    BoardPage                m_boardPage;
    std::string              m_boardReason;             // why the leaderboard is empty
    bool                     m_boardMore = false;       // the server may have places after the list
    bool                     m_boardAbove = true;       // and before it
    AwardSet                 m_awardSet;
    size_t                   m_latestAt = 0;
    std::vector<std::pair<MapChoice, std::string>> m_chosen;   // the rotation: map and game mode
    int                      m_chosenAt = -1;
    int                      m_availableAt = -1;
    std::map<std::string, bool> m_pictures;             // "game:" sources that exist or not
    bool                     m_wasLoggedIn = true;
    bool                     m_downloading = false;
    std::vector<BindingRow>  m_bindings;                // the rows of the controls page
    int                      m_captureFrames = 0;       // above 0: a key capture is waiting
    int                      m_captureInput = 0;
    std::string              m_captureMap;
    bool                     m_captureNegative = false;
    bool                     m_captureAlternate = false;
    ULONGLONG                m_ignoreClicksUntil = 0;
};

void CommandListener::ProcessEvent(Rml::Event& event)
{
    Rml::Element* element = event.GetCurrentElement();
    if (element)
        m_ui.command(m_command, element);
}

} // namespace

Ui* Ui::create(Backend& backend, void* d3dDevice, const std::vector<std::string>& pageDirectories)
{
    if (!d3dDevice)
        return nullptr;
    std::unique_ptr<UiImpl> ui(new UiImpl(backend, static_cast<IDirect3DDevice9*>(d3dDevice), pageDirectories));
    if (!ui->initialise())
        return nullptr;
    return ui.release();
}

} // namespace modernmenu
