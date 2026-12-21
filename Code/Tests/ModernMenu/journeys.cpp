// [TEMP] Test scaffolding: plays user journeys on the modern menu pages outside the game and checks
// what the pages ask of the engine (ModernMenuUi.h, Backend) against journeys.txt. The expected
// calls in journeys.txt were written from the scripts of the retail Flash menu; the Flash menu
// itself does not run here. No game code runs: the engine side of the Backend is not tested.
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "ModernMenuUi.h"

using namespace modernmenu;

static std::vector<std::string> g_trace;
static void note(const char* format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    g_trace.push_back(line);
}

static std::string g_pagesDirectory;

struct Recorder : Backend
{
    bool logged = false, running = false, ready = false, auto_ = false, listed = false, asked = false;
    std::string message, map = "InfantryPlayerInputControlMap";
    std::vector<ProfileRow> rows;

    void quit() override { note("quit"); }
    void resumeGame() override { note("resume"); }
    void leaveGame() override { note("disconnect"); running = false; }
    void joinServer(const std::string& a, int p, const std::string& pw) override { note("join %s %d%s%s", a.c_str(), p, pw.empty() ? "" : " pw=", pw.c_str()); }
    void useClassicMenu() override { note("classic"); }
    bool isGameRunning() override { return running; }
    std::string playerName() override { return logged ? "Tester" : ""; }
    std::string startBattle(const std::string& m, float s) override { note("startBattle %s %g", m.c_str(), s); return ""; }
    std::string version() override { return "1.5.3153-802.0"; }
    std::string prefix;
    std::string namePrefix() override { return prefix; }
    void setNamePrefix(const std::string& p) override { prefix = p; note("namePrefix %s", p.c_str()); }
    std::vector<Army> armies() override
    {
        Kit kit;
        kit.name = "Anti-tank";
        KitItem item;
        item.id = "kni_knife";
        item.name = "Knife";
        kit.items.push_back(item);
        item.id = "usrif_dao12";
        item.name = "DAO-12";
        item.unlock = true;
        kit.items.push_back(item);
        Army army;
        army.name = "Army one";
        army.kits = { kit, kit };
        army.kits[1].name = "Assault";
        return { army };
    }
    void resetSettings(const std::string& g) override { note("reset %s", g.c_str()); }
    bool popMessage(std::string& out) override
    {
        if (message.empty())
            return false;
        out = message;
        message.clear();
        return true;
    }
    float loadingProgress() override { return 0.5f; }
    std::string loadingFile() override { return "file.con"; }
    std::string serverName() override { return "Test server"; }
    RoundResult roundResult() override { RoundResult r; r.teams[0].name = "US"; r.teams[1].name = "MEC"; return r; }
    bool canJoinGame() override { return ready; }
    void joinGame() override { note("readyToPlay"); }
    std::vector<MapChoice> maps(const std::string& mode, bool bots) override
    {
        std::vector<MapChoice> r;
        MapChoice c;
        if (std::getenv("BF2_JOURNEY_SIZE"))                           // screenshots: real map names
        {
            for (const char* name : { "Gulf Of Oman", "Midnight Sun", "Operation Clean Sweep", "Road To Jalalabad",
                                      "Songhua Stalemate", "Strike At Karkand", "Taraba Quarry", "Zatar Wetlands" })
            {
                c.path = c.name = name;
                c.size = 16;
                r.push_back(c);
            }
            return r;
        }
        c.path = mode == "gpm_coop" ? "coop_map" : bots ? "ai_map" : "any_map";
        c.name = c.path;
        c.size = 16;
        r.push_back(c);
        c.size = 64;
        r.push_back(c);
        return r;
    }
    GameSetup gameSetupDefaults() override { GameSetup s; s.serverName = "My server"; s.roundsPerMap = 2; return s; }
    static std::string rotationText(const GameSetup& s)
    {
        std::string text;
        for (const RotationEntry& e : s.rotation)
            text += (text.empty() ? "" : ",") + e.path + ":" + e.mode;
        return text;
    }
    std::string createGame(const GameSetup& s) override
    {
        note("createGame %s %s %d bots=%d skill=%g count=%d name=%s pw=%s players=%d rounds=%d time=%d tickets=%d spawn=%d ff=%d balance=%d infantry=%d ratio=%d revive=%d maps=%s",
             s.mode.c_str(), s.map.c_str(), s.mapSize, s.bots, s.botSkill, s.botCount, s.serverName.c_str(),
             s.password.c_str(), s.maxPlayers, s.roundsPerMap, s.timeLimit, s.ticketRatio, s.spawnTime, s.friendlyFire,
             s.autoBalance, s.infantryOnly, s.teamRatio, s.reviveTime, rotationText(s).c_str());
        return "";
    }
    std::string instantBattle() override { note("instantBattle"); return ""; }
    bool deleteProfile(int i) override { note("deleteProfile %d", i); return true; }
    void clearHistory() override { note("clearHistory"); }
    bool autoReady() override { return auto_; }
    LoadingInfo loadingInfo() override { LoadingInfo i; i.map = "Some map"; i.mode = "gpm_cq - 64"; i.welcome = "Welcome"; return i; }
    void beginSettings(const std::string& g) override { note("revert %s", g.c_str()); }
    bool loadSetting(const std::string& key, Setting& o) override
    {
        if (key == "controls.map") { o.value = map; return false; }
        o.value = "1";
        o.choices = { { "1", "One" }, { "2", "Two" } };
        return true;
    }
    void storeSetting(const std::string& k, const std::string& v) override
    {
        if (k == "controls.map")
            map = v;
        else
            note("store %s=%s", k.c_str(), v.c_str());
    }
    std::string applySettings(const std::string& g) override { note("apply %s", g.c_str()); return "Saved."; }
    void videoPreset(int n) override { note("preset %d", n); }
    void browse(const std::string& s) override { note("browse %s", s.c_str()); asked = true; }
    std::vector<BindingRow> bindingRows() override
    {
        BindingRow b; b.input = 4; b.label = "Fire"; b.primary = "Mouse";
        if (!std::getenv("BF2_JOURNEY_FULL"))
            return { b };
        std::vector<BindingRow> rows;                                  // screenshots: a full page
        b.map = "LandPlayerInputControlMap";
        const struct { int column; const char* section; int count; } blocks[] = {
            { 0, "WEAPON", 12 }, { 1, "MOVEMENT", 6 }, { 1, "CAMERA POSITIONS", 4 }, { 2, "POSITIONS", 8 } };
        for (const auto& block : blocks)
            for (int i = 0; i < block.count; ++i)
            {
                b.column = block.column;
                b.section = block.section;
                b.label = std::string(block.section) + " " + std::to_string(i + 1);
                rows.push_back(b);
            }
        return rows;
    }
    std::string captureBinding(const std::string&, int i, bool n, bool a) override { note("capture %d %d %d", i, n, a); return ""; }
    void resetControls() override { note("resetControls"); }
    std::string loginOnline(const std::string& a, const std::string& b, bool r) override
    {
        note("loginOnline %s %s %d", a.c_str(), b.c_str(), r);
        return "";
    }
    std::string createOnlineAccount(const std::string& n, const std::string& e, const std::string& p, const std::string& c, bool r) override
    {
        note("createOnlineAccount %s %s %s %s %d", n.c_str(), e.c_str(), p.c_str(), c.c_str(), r);
        return "";
    }
    static ListItem item(int id) { ListItem i; i.id = id; i.columns = { "a", "b", "c" }; i.enabled = true; i.extra = true; return i; }
    std::vector<ListItem> demos() override { return { item(3) }; }
    void playDemo(int i) override { note("playDemo %d", i); }
    void deleteDemo(int i) override { note("deleteDemo %d", i); }
    std::vector<ListItem> bookmarks() override { return { item(2) }; }
    std::string downloadBookmark(int i) override { note("downloadDemo %d", i); return ""; }
    void removeBookmark(int i) override { note("removeBookmark %d", i); }
    std::string downloadStatus() override { return ""; }
    void cancelDownload() override { note("cancelDownload"); }
    std::vector<Choice> countries() override
    {
        std::vector<Choice> list(4);
        list[0].value = "US"; list[0].label = "United States";
        list[1].value = "UK"; list[1].label = "United Kingdom";
        list[3].value = "NO"; list[3].label = "Norway";
        return list;
    }
    bool micTest(bool on) override { note("micTest %d", on); return on; }
    float micLevel() override { return 0.5f; }
    std::vector<ListItem> mods() override { return { item(1) }; }
    void activateMod(int i) override { note("activateMod %d", i); }
    void modHomepage(int i) override { note("modHomepage %d", i); }
    bool unlocks(int, std::vector<ListItem>& o, int& a, std::string&) override { a = 1; o = { item(11) }; return true; }
    bool searchPlayers(const std::string& name, std::vector<ListItem>& o, std::string&) override
    {
        note("searchPlayers %s", name.c_str());
        ListItem found = item(42);
        found.columns = { "Other" };
        o = { found };
        return true;
    }
    std::string unlock(int i) override { note("unlock %d", i); return ""; }
    bool awards(int, AwardSet& out, std::string&) override
    {
        AwardEntry e;
        e.id = 1031105;
        e.owned = true;
        e.name = "Medal of tests";
        e.description = "For testing.";
        e.lastDate = "1-Jan-06";
        out.latest = { e };
        out.medals = { e };
        return true;
    }
    bool browsing() override { return false; }
    bool serversPending() override { return false; }
    int servers = 1;
    bool locked = false;
    bool serverList(std::vector<ServerRow>& out, long long& revision) override
    {
        if (!asked || revision == 1)
            return false;
        revision = 1;
        ServerRow r;
        r.name = "Alpha";
        r.address = "10.0.0.1";
        r.players = 4;
        r.maxPlayers = 16;
        r.queryPort = 29900;
        r.hostPort = 16567;
        r.password = locked;
        out.assign(static_cast<size_t>(servers), r);
        if (servers == 2)
        {
            out[1].name = "Bravo";
            out[1].address = "10.0.0.2";
            out[1].players = 9;
            out[1].ranked = true;
        }
        return true;
    }
    void joinListed(const ServerRow& r, const std::string& pw) override { note("joinListed %s:%d pw=%s", r.address.c_str(), r.hostPort, pw.c_str()); }
    void setFavourite(const ServerRow& r, bool f) override { note("favourite %s %d", r.address.c_str(), f); }
    bool serverDetails(const ServerRow& r, std::vector<StatLine>&, std::vector<std::vector<std::string>>&, std::string&) override
    {
        note("serverDetails %s", r.address.c_str());
        return true;
    }
    bool loggedIn() override { return logged; }
    std::vector<ProfileRow> profiles() override { return rows; }
    bool login(int i, const std::string& p, bool remember) override { note("login %d%s%s%s", i, p.empty() ? "" : " pw=", p.c_str(), remember ? " remember" : ""); logged = true; return true; }
    bool createProfile(const std::string& n) override
    {
        note("createProfile %s", n.c_str());
        ProfileRow r;
        r.index = static_cast<int>(rows.size());
        r.name = n;
        rows.push_back(r);
        return true;
    }
    void logOut() override { note("logout"); logged = false; }
    bool playerStats(int pid, StatTable& out, std::string&) override
    {
        note("playerStats %d", pid);
        out.nick = pid ? "Other" : "Tester";
        out.rankName = "Sergeant";
        out.globals = { { "Wins", "3" } };
        out.teamwork = { { "Heals", "7" } };
        out.combat = { { "Kills", "9" } };
        out.kits = { { "", { "Assault", "1", "2", "0.5", "0:10" } } };
        if (std::getenv("BF2_JOURNEY_FULL"))                           // screenshots: a full page
        {
            const std::string images = "game:Menu/External/FlashMenu/images/";
            out.rankImage = images + "ranks/front/rank_5.png";
            out.rankProgress = 0.3f;
            out.globals = { { "Global score", "1325" }, { "Wins", "39" }, { "Losses", "44" },
                            { "Teamwork score", "41" }, { "Combat score", "2222" }, { "Commander score", "10" } };
            out.opponent = out.victim = "[B] $!\xA3NT";
            out.opponentRank = out.victimRank = images + "ranks/front/rank_5.png";
            for (const char* line : { "Teamwork score", "Captured CP", "Capture Assist", "Defended CP", "Kill assists",
                                      "Heal", "Revive", "Support", "Repair", "Driver score" })
                out.teamwork.push_back({ line, "41" });
            out.teamwork.erase(out.teamwork.begin());
            out.armies.clear();
            for (const char* army : { "US", "mec", "ch", "eu" })
                out.armies.push_back({ images + "bigflag_" + army + ".png",
                                       { "United States Marine Corps", "13:58:34", "24", "22" } });
            for (int i = 0; i < 14; ++i)
                out.maps.push_back({ "", { "Strike At Karkand", i % 2 ? "0:00:00" : "7:43:59", "15", "12" } });
            out.accuracy = "11%";
            for (int i = 0; i < 13; ++i)
                out.weapons.push_back({ "", { "Grenade launcher", "219", "217", "15%", "219:217", "3:52:04" } });
        }
        return true;
    }
    std::vector<BoardCategory> leaderboardCategories() override
    {
        std::vector<BoardCategory> list(2);
        list[0].name = "Scores";
        list[1].name = "Kits";
        BoardInfo board;
        board.name = "Overall";
        list[0].boards.push_back(board);
        list[1].boards.push_back(board);
        board.id = 2;
        board.name = "Commander";
        list[0].boards.push_back(board);
        return list;
    }
    bool leaderboard(int category, int board, int position, BoardPage& out, std::string&) override
    {
        note("leaderboard %d %d %d", category, board, position);
        BoardRow row;
        row.position = position;
        row.pid = 42;
        row.nick = "Other";
        row.values = { "100" };
        out.headers = { "SCORE" };
        out.rows = { row };
        out.total = 100;
        out.ownPosition = 55;
        if (std::getenv("BF2_JOURNEY_FULL"))                           // screenshots: a list to scroll
        {
            out.rows.clear();
            const std::string images = "game:Menu/External/FlashMenu/images/";
            for (int n = position; n < position + 20 && n <= 100; ++n)
            {
                row.position = n;
                row.pid = n == 55 ? 7 : 1000 + n;
                row.nick = n == 55 ? "Hjaldrgud" : "Player " + std::to_string(n);
                row.rank = images + "ranks/front/rank_5.png";
                row.values = { std::to_string(5000 - n * 13) };
                out.rows.push_back(row);
            }
            out.ownPid = 7;
        }
        return true;
    }
    bool leaderboardPlace(int, int, int pid, BoardRow& out) override
    {
        if (!std::getenv("BF2_JOURNEY_FULL"))
            return false;
        out.position = pid ? 3 : 55;
        out.pid = pid ? pid : 7;
        out.nick = pid ? "Other" : "Hjaldrgud";
        out.values = { "100" };
        return true;
    }
    // The journeys count the requests of the pages: no list that grows by itself.
    bool leaderboardScroll() override { return std::getenv("BF2_JOURNEY_FULL") != nullptr; }
    bool readGameFile(const std::string& path, std::string& data) override
    {
        // Loose game files for screenshots: a folder that holds "Menu/External/FlashMenu/...".
        // BF2_JOURNEY_ZIPPAGES: the pages come through here as "ModernMenu/<name>", like from a zip.
        const char* root = std::getenv("BF2_JOURNEY_GAMEFILES");
        std::FILE* file = root ? std::fopen((std::string(root) + "/" + path).c_str(), "rb") : nullptr;
        if (!file && std::getenv("BF2_JOURNEY_ZIPPAGES") && path.compare(0, 11, "ModernMenu/") == 0)
            file = std::fopen((g_pagesDirectory + "/" + path.substr(11)).c_str(), "rb");
        if (!file)
            return false;
        data.clear();
        char block[65536];
        for (size_t n; (n = std::fread(block, 1, sizeof block, file)) != 0;)
            data.append(block, n);
        std::fclose(file);
        return true;
    }
    void playSound(const std::string&) override {}                        // sounds are not compared
    bool gameVideoFrame(VideoFrame&) override { return false; }
    void log(const std::string& line) override
    {
        if (line.find("unknown page command") != std::string::npos)
            note("ERROR %s", line.c_str());
    }
};

static void save(IDirect3DDevice9* d, const std::string& name, int w, int h)
{
    IDirect3DSurface9 *back = 0, *copy = 0;
    d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    d->CreateOffscreenPlainSurface(w, h, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, 0);
    if (FAILED(d->GetRenderTargetData(back, copy)))
        printf("  shot: the back buffer could not be read\n");
    D3DLOCKED_RECT rect;
    copy->LockRect(&rect, 0, D3DLOCK_READONLY);
    BITMAPFILEHEADER file = { 0x4D42, static_cast<DWORD>(54 + w * h * 4), 0, 0, 54 };
    BITMAPINFOHEADER info = { 40, w, -h, 1, 32, BI_RGB };
    FILE* out = fopen(name.c_str(), "wb");
    if (out)
    {
        fwrite(&file, 14, 1, out);
        fwrite(&info, 40, 1, out);
        for (int y = 0; y < h; ++y)
            fwrite(static_cast<char*>(rect.pBits) + y * rect.Pitch, 4, w, out);
        fclose(out);
    }
    copy->UnlockRect();
    copy->Release();
    back->Release();
}

int main(int argc, char** argv)
{
    if (argc < 3) { puts("usage: journeys <pages directory> <journeys.txt>"); return 2; }
    int W = 1600, H = 900;
    if (const char* size = std::getenv("BF2_JOURNEY_SIZE"))       // "1600x1000", for screenshots
        std::sscanf(size, "%dx%d", &W, &H);
    HWND window = CreateWindowA("STATIC", "journeys", WS_POPUP, 0, 0, W, H, 0, 0, 0, 0);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS present = {};
    present.Windowed = TRUE;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.BackBufferWidth = W;
    present.BackBufferHeight = H;
    present.BackBufferFormat = D3DFMT_X8R8G8B8;
    present.hDeviceWindow = window;
    IDirect3DDevice9* device = 0;
    if (FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, &device)))
    { puts("no device"); return 2; }

    std::ifstream script(argv[2]);
    if (!script) { puts("no journey file"); return 2; }

    Recorder* recorder = 0;
    Ui* ui = 0;
    Page page = Page::MainMenu;
    std::string journey;
    size_t checked = 0;
    int journeys = 0, failures = 0, journeyFailures = 0, number = 0;

    const auto frame = [&] {
        device->BeginScene();
        if (!ui->draw(page, device))
            note("ERROR draw failed");
        device->EndScene();
    };
    const auto fail = [&](const std::string& text) {
        printf("  FAIL %s (line %d): %s\n", journey.c_str(), number, text.c_str());
        ++failures;
        ++journeyFailures;
    };
    const auto finish = [&] {
        if (!ui)
            return;
        for (; checked < g_trace.size(); ++checked)
            fail("call that was not expected: " + g_trace[checked]);
        printf("%s %s\n", journeyFailures ? "FAIL" : "PASS", journey.c_str());
        delete ui;
        delete recorder;
        ui = 0;
    };

    std::string line;
    while (std::getline(script, line))
    {
        ++number;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        const size_t space = line.find(' ');
        const std::string verb = line.substr(0, space);
        const std::string rest = space == std::string::npos ? std::string() : line.substr(space + 1);
        if (verb == "journey")
        {
            finish();
            journey = rest;
            journeyFailures = 0;
            ++journeys;
            g_trace.clear();
            checked = 0;
            page = Page::MainMenu;
            recorder = new Recorder();
            g_pagesDirectory = argv[1];
            ui = Ui::create(*recorder, device, std::getenv("BF2_JOURNEY_ZIPPAGES")
                                                   ? std::vector<std::string>() : std::vector<std::string>{ argv[1] });
            if (!ui) { puts("no ui"); return 2; }
            continue;
        }
        if (verb == "state")
        {
            std::istringstream words(rest);
            std::string key, value;
            words >> key;
            std::getline(words >> std::ws, value);
            if (key == "logged") recorder->logged = value == "1";
            else if (key == "running") recorder->running = value == "1";
            else if (key == "ready") recorder->ready = value == "1";
            else if (key == "autoready") recorder->auto_ = value == "1";
            else if (key == "message") recorder->message = value;
            else if (key == "locked") recorder->locked = value == "1";
            else if (key == "servers") recorder->servers = std::atoi(value.c_str());
            else if (key == "profile")
            {
                ProfileRow r;
                r.index = static_cast<int>(recorder->rows.size());
                r.online = value.size() > 7 && value.substr(value.size() - 7) == " online";
                r.name = r.online ? value.substr(0, value.size() - 7) : value;
                recorder->rows.push_back(r);
            }
            else fail("unknown state " + key);
            frame();
            continue;
        }
        if (verb == "page")
        {
            page = rest == "loading" ? Page::Loading : rest == "endofround" ? Page::EndOfRound : Page::MainMenu;
            frame();
            frame();
            continue;
        }
        frame();
        if (verb == "click")
        {
            if (!ui->testClick(rest))
                fail("no visible element does '" + rest + "'");
            frame();
            frame();
        }
        else if (verb == "set")
        {
            const size_t gap = rest.find(' ');
            const std::string id = rest.substr(0, gap);
            if (!ui->testSet(id, gap == std::string::npos ? std::string() : rest.substr(gap + 1)))
                fail("no element " + id);
            frame();
        }
        else if (verb == "wait")
        {
            Sleep(700);
            frame();
            frame();
        }
        else if (verb == "bench")
        {
            // [TEMP] times the next frames: the one that takes the server list over and draws it.
            Sleep(700);
            for (int i = 0; i < 2; ++i)
            {
                LARGE_INTEGER rate, from, to;
                QueryPerformanceFrequency(&rate);
                QueryPerformanceCounter(&from);
                frame();
                QueryPerformanceCounter(&to);
                printf("  bench %s: frame %d %.1f ms\n", rest.c_str(), i + 1,
                       1000.0 * (to.QuadPart - from.QuadPart) / rate.QuadPart);
            }
        }
        else if (verb == "shot")                   // saves the shown page as a .bmp, for a look at it
        {
            device->Clear(0, 0, D3DCLEAR_TARGET, 0x00400000, 1.0f, 0);
            frame();
            frame();
            save(device, rest, W, H);
        }
        else if (verb == "expect")
        {
            if (checked >= g_trace.size())
                fail("missing call: " + rest);
            else if (g_trace[checked] != rest)
                fail("expected '" + rest + "', got '" + g_trace[checked++] + "'");
            else
                ++checked;
        }
        else if (verb == "shows")
        {
            const size_t gap = rest.find(' ');
            const std::string id = rest.substr(0, gap);
            const std::string wanted = rest.substr(gap + 1);
            const std::string text = ui->testText(id);
            if (text.find(wanted) == std::string::npos)
                fail("#" + id + " does not show '" + wanted + "': '" + text + "'");
        }
        else
            fail("unknown verb " + verb);
    }
    finish();
    printf("%d journeys, %d failed checks\n", journeys, failures);
    return failures ? 1 : 0;
}
