// [CHOSEN, not recovered] Modern menu pages on RmlUi.
//
// Pages are plain files (.rml/.rcss) that a mod can replace. A page talks to the game with inline
// commands, for example onclick="join". The page ids that the code fills are listed in README.md.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ModernMenuUi.h"
#include "ModernMenuRenderer.h"
#include "ModernMenuVideoFile.h"

#include <RmlUi/Core.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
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

class UiImpl;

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
    UiImpl(Backend& backend, IDirect3DDevice9* device, const std::string& pages)
        : m_backend(backend), m_pages(pages), m_system(backend), m_renderer(device), m_instancer(*this),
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
        Rml::SetRenderInterface(&m_renderer);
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
        m_width = static_cast<int>(desc.Width);
        m_height = static_cast<int>(desc.Height);

        D3DDEVICE_CREATION_PARAMETERS creation = {};
        if (SUCCEEDED(device->GetCreationParameters(&creation)))
            m_window = creation.hFocusWindow;

        m_context->SetDimensions(Rml::Vector2i(m_width, m_height));
        // Pages are written for 1080 lines; everything in dp scales with the video mode.
        m_context->SetDensityIndependentPixelRatio(m_height / 1080.0f);

        reloadIfChanged();
        if (!show(page))
            return false;
        refresh(page);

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

        if (!m_renderer.beginFrame(m_width, m_height))
            return false;
        if (movie)
            m_renderer.drawBackground(movie, frame.width, frame.height, frame.u, frame.v, m_width, m_height);
        m_context->Render();
        m_renderer.endFrame();
        return true;
    }

    void mouseMove(int x, int y) override
    {
        // Client coordinates to back buffer pixels (they differ in a stretched window).
        RECT client = {};
        if (m_window && GetClientRect(m_window, &client) && client.right > 0 && client.bottom > 0)
        {
            x = MulDiv(x, m_width, client.right);
            y = MulDiv(y, m_height, client.bottom);
        }
        if (m_context)
            m_context->ProcessMouseMove(x, y, 0);
    }

    void mouseButton(bool down) override
    {
        if (!m_context)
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

    // A page command. Commands run while RmlUi dispatches the event, so they must not unload
    // documents; page changes only set a flag.
    void command(const Rml::String& text, Rml::Element* element)
    {
        const size_t space = text.find(' ');
        const Rml::String name = text.substr(0, space);
        const Rml::String argument = space == Rml::String::npos ? Rml::String() : text.substr(space + 1);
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
        else if (name == "singleplayer")
            m_backend.startSinglePlayer(std::atoi(argument.c_str()));
        else if (name == "join")
            join(element->GetOwnerDocument());
        else if (name == "show")
            showPanel(element->GetOwnerDocument(), argument);
        else
            m_backend.log("modern menu: unknown page command '" + text + "'");
    }

private:
    bool loadFonts()
    {
        char windows[MAX_PATH] = {};
        GetWindowsDirectoryA(windows, MAX_PATH);
        const std::string fonts = std::string(windows) + "/Fonts/";
        bool any = false;
        any |= Rml::LoadFontFace(fonts + "segoeui.ttf");
        Rml::LoadFontFace(fonts + "segoeuib.ttf");
        Rml::LoadFontFace(fonts + "seguisb.ttf");
        // Fonts that the page set brings along.
        WIN32_FIND_DATAA found;
        HANDLE search = FindFirstFileA((m_pages + "/fonts/*.ttf").c_str(), &found);
        if (search != INVALID_HANDLE_VALUE)
        {
            do
                any |= Rml::LoadFontFace(m_pages + "/fonts/" + found.cFileName);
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
        for (const char* name : { "/background.mp4", "/background.wmv" })
        {
            const std::string file = m_pages + name;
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
        const std::string file = m_pages + (page == Page::MainMenu ? "/mainmenu.rml"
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
        m_levelsFilled = false;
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
            Rml::String rml;
            int rows = 0;
            for (const RoundPlayer& player : result.teams[t].players)
            {
                if (++rows > 16 && !player.local)
                    continue;
                rml += player.local ? "<div class=\"row local\">" : "<div class=\"row\">";
                rml += "<span class=\"name\">" + Rml::StringUtilities::EncodeRml(player.name) + "</span>";
                for (const int value : { player.score, player.kills, player.deaths })
                    rml += "<span class=\"num\">" + std::to_string(value) + "</span>";
                rml += "</div>";
            }
            list->SetInnerRML(rml);
        }
        m_resultFilled = true;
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
            return;
        }

        m_document->SetClass("ingame", m_backend.isGameRunning());
        setText("player", m_backend.playerName());
        std::string message;
        if (m_backend.popMessage(message))
            setText("message", message);
        if (!m_levelsFilled)
        {
            if (Rml::Element* list = m_document->GetElementById("levels"))
            {
                Rml::String rml;
                for (const SinglePlayerEntry& entry : m_backend.singlePlayerLevels())
                {
                    char open[64];
                    std::snprintf(open, sizeof(open), "<button sound=\"playNow\" onclick=\"singleplayer %d\">", entry.index);
                    rml += open + Rml::StringUtilities::EncodeRml(entry.title) + "</button>";
                }
                list->SetInnerRML(rml);
            }
            m_levelsFilled = true;
        }
    }

    void join(Rml::ElementDocument* document)
    {
        auto* input = rmlui_dynamic_cast<Rml::ElementFormControl*>(document->GetElementById("address"));
        if (!input)
            return;
        std::string address = input->GetValue();
        int port = 16567;
        const size_t colon = address.find(':');
        if (colon != std::string::npos)
        {
            port = std::atoi(address.c_str() + colon + 1);
            address.resize(colon);
        }
        if (!address.empty() && port > 0 && port < 65536)
            m_backend.joinServer(address, port);
    }

    // show <id>: makes one panel visible and hides the other elements with class "panel".
    void showPanel(Rml::ElementDocument* document, const Rml::String& id)
    {
        Rml::ElementList panels;
        document->GetElementsByClassName(panels, "panel");
        for (Rml::Element* panel : panels)
            panel->SetClass("open", panel->GetId() == id && !panel->IsClassSet("open"));
    }

    Backend&                 m_backend;
    std::string              m_pages;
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
    unsigned long long       m_newest = 0;
    ULONGLONG                m_lastCheck = 0;
    unsigned                 m_failedPages = 0;
    bool                     m_initialised = false;
    bool                     m_reload = false;
    bool                     m_levelsFilled = false;
    bool                     m_resultFilled = false;
};

void CommandListener::ProcessEvent(Rml::Event& event)
{
    Rml::Element* element = event.GetCurrentElement();
    if (element)
        m_ui.command(m_command, element);
}

} // namespace

Ui* Ui::create(Backend& backend, void* d3dDevice, const std::string& pageDirectory)
{
    if (!d3dDevice)
        return nullptr;
    std::unique_ptr<UiImpl> ui(new UiImpl(backend, static_cast<IDirect3DDevice9*>(d3dDevice), pageDirectory));
    if (!ui->initialise())
        return nullptr;
    return ui.release();
}

} // namespace modernmenu
