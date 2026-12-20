// [TEMP] [CHOSEN, not recovered] Content-free fixtures for history, rotation and filename codecs.
#include <deque>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "../BF2/Game/GameLogic/ScoreSystem/TeamScore.h"
#include "../BF2/Game/Main/BF2FrameInterpolator.h"
#undef private
#include "../BF2/Game/MapList.h"
#include "../BF2/Game/Main/StatsMonitor.h"
#include "../BF2/Core/Debug.h"
#include "../BF2/Core/SystemInfo.h"
#include "../BF2/IO/BitStream.h"
#include "../BF2/IO/Input/Input.h"
#include <climits>
#include <cstdio>
#include <cstring>

namespace dice { namespace hfe {
class ClassManager;
class IGame;
ClassManager* classManager = nullptr;
IGame* game = nullptr;

// Fixed system-information observer for deterministic filename formatting.
ISystemInfo::ISystemInfo() {}
ISystemInfo::~ISystemInfo() {}
struct FilenameSystemInfo : ISystemInfo {
    mutable int nameReads = 0, timeReads = 0;
    std::string name = "machine:name";
    const std::string& getComputerName() const override { ++nameReads; return name; }
    std::string getDateTimeString() const override { ++timeReads; return "2005-06-21 12:34:56"; }
    unsigned int getNumberOfPageFaults() const override { return 0; }
    unsigned int getMemoryUsage() const override { return 0; }
    void getMemoryInfo(unsigned int&, unsigned int&) const override {}
    bool getIsDebuggerInstalled() const override { return false; }
};
FilenameSystemInfo filenameSystemInfo;
ISystemInfo* systemInfo() { return &filenameSystemInfo; }
} }

using namespace dice::hfe;
namespace {
int failures;
void check(bool condition, const char* description)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL %s\n", description);
        ++failures;
    }
}

void history()
{
    world::TeamScore original;
    original.m_teamId = 321;
    original.m_roundsWon = 123;
    std::memset(original._gap44, 0x5a, sizeof(original._gap44));
    const int scores[] = {-1, 2, -3, 4, -5, 6, -7, 0, 7, -6, 5, -4, 3, -2, 1, INT_MIN};
    std::memcpy(original.m_block, scores, sizeof(scores));
    original.m_tickets = 9999;
    original.m_ticketState = -9;
    original.m_ticketBleed = true;

    for (unsigned int prefix = 0; prefix < 8; ++prefix) {
        unsigned char bytes[16] = {};
        io::BitStream stream(bytes, sizeof(bytes));
        unsigned int padding = 0x55;
        stream.writeBits(&padding, prefix);
        check(original.writeStateToStream(&stream), "history writes");
        check(stream.m_bitPos == prefix + 73, "history width is 73 bits");

        // Independent nibble packing of the original ELF's field sequence.
        unsigned char expected[16] = {};
        for (unsigned int bit = 0; bit < prefix; ++bit)
            expected[bit / 8] |= ((padding >> bit) & 1u) << (bit % 8);
        int wire[18];
        std::memcpy(wire, scores, 13 * sizeof(int));
        wire[13] = original.m_tickets;
        std::memcpy(wire + 14, scores + 13, 3 * sizeof(int));
        wire[17] = original.m_ticketState;
        for (unsigned int i = 0; i < 18; ++i) {
            const unsigned int magnitude = wire[i] < 0 ? 0u - static_cast<unsigned int>(wire[i])
                                                        : static_cast<unsigned int>(wire[i]);
            const unsigned int nibble = ((magnitude & 7u) << 1) | (wire[i] < 0 ? 1u : 0u);
            for (unsigned int bit = 0; bit < 4; ++bit) {
                const unsigned int pos = prefix + i * 4 + bit;
                expected[pos / 8] |= ((nibble >> bit) & 1u) << (pos % 8);
            }
        }
        expected[(prefix + 72) / 8] |= 1u << ((prefix + 72) % 8);
        check(std::memcmp(bytes, expected, sizeof(bytes)) == 0, "history signed magnitudes and field order");

        world::TeamScore decoded;
        decoded.m_teamId = 91;
        decoded.m_roundsWon = 72;
        std::memset(decoded._gap44, 0x6b, sizeof(decoded._gap44));
        stream.setReadMode();
        stream.m_readBitPos = prefix;
        check(decoded.readStateFromStream(&stream), "history reads");
        check(stream.m_readBitPos == prefix + 73, "history read cursor");
        for (int i = 0; i < 16; ++i)
            check(decoded.m_block[i] == (i == 15 ? 0 : scores[i]), "score fields retain sign with truncated magnitude");
        check(decoded.m_tickets == 7 && decoded.m_ticketState == -1 && decoded.m_ticketBleed,
              "tickets truncate without clamping and bleed follows state");
        check(decoded.m_teamId == 91 && decoded.m_roundsWon == 72 && decoded._gap44[0] == 0x6b
              && decoded._gap44[sizeof(decoded._gap44) - 1] == 0x6b, "history leaves omitted fields alone");
    }

    // Filter the shipped Error diagnostics to reach their error-latch cleanup.
    turnOffAllDebug(DebugTypeError);
    unsigned char shortBuffer[2] = {};
    io::BitStream shortStream(shortBuffer, sizeof(shortBuffer));
    check(!original.writeStateToStream(&shortStream), "short history write refuses");
    check(shortStream.m_bitPos == 16 && !shortStream.hasError() && shortStream.m_errorCode == 0,
          "failed write retains partial cursor and clears latch");
    shortStream.setReadMode();
    world::TeamScore partial;
    check(!partial.readStateFromStream(&shortStream), "short history read refuses");
    check(shortStream.m_readBitPos == 16 && !shortStream.hasError() && partial.m_block[0] == -1
          && partial.m_block[3] == 4 && partial.m_block[4] == 0, "failed read retains partial state and clears latch");
    turnOnAllDebug(DebugTypeError);
}

void seed(MapList& maps, bool modifiable = true)
{
    maps.m_entries.clear();
    for (int i = 0; i < 3; ++i)
        maps.m_entries.push_back(MapList::Entry{std::string(1, static_cast<char>('a' + i)), "cq", 16});
    maps.m_currentMap = 2;
    maps.m_modifiableOverride = modifiable;
    maps.m_dirty = false;
    maps.m_dataBlockValid = true;
}

void rotation()
{
    MapList maps;
    check(!maps.moveDown(0) && !maps.moveUp(0) && !maps.isCurrentEntryPlasma(), "empty rotation rejects movement and plasma");
    seed(maps);
    check(!maps.moveUp(0) && !maps.moveDown(2) && !maps.moveDown(-1) && !maps.moveUp(3), "rotation bounds");
    check(maps.moveDown(0), "move down succeeds");
    check(maps.m_entries[0].name == "b" && maps.m_entries[1].name == "a" && maps.m_entries[2].name == "c",
          "down inserts after successor then erases");
    check(maps.m_currentMap == 1 && maps.isDirty() && !maps.m_dataBlockValid, "down selection and cache follow removeEntry");
    seed(maps);
    check(maps.moveUp(2), "move up succeeds");
    check(maps.m_entries[0].name == "a" && maps.m_entries[1].name == "c" && maps.m_entries[2].name == "b"
          && maps.m_currentMap == 2, "up retains the shipped current-index arithmetic");
    seed(maps, false);
    check(maps.moveDown(0) && maps.m_entries.size() == 4 && maps.m_entries[2].name == "a",
          "down inserts even when removal is refused");
    check(!maps.isDirty() && maps.m_dataBlockValid && maps.m_currentMap == 2, "refused removal leaves flags and index unchanged");
    seed(maps, false);
    check(maps.moveUp(2) && maps.m_entries.size() == 4 && maps.m_entries[1].name == "c"
          && maps.m_entries[3].name == "c", "up retains copied entry when removal is refused");
    seed(maps);
    maps.m_entries.resize(1);
    check(!maps.moveDown(0), "one-entry rotation cannot move down");

    seed(maps);
    maps.m_entries[0].name.assign("a\0b", 3);
    // ELF 0x0806303F/4A and 0x08063189 preserve an unsigned 16-bit map size.
    maps.m_entries[0].mapSize = 65534;
    maps.m_currentMap = -1;
    maps.internalSetDirty();
    const unsigned char* block = maps.getDataBlock();
    const unsigned char expected[] = {3,0,255,255,3,0,'a',0,'b',2,0,'c','q',254,255};
    check(std::memcmp(block, expected, sizeof(expected)) == 0, "rotation wire lengths, embedded NUL, unsigned size and index bits");
    MapList decoded;
    decoded.updateFromDataBlock(block, 0);
    check(decoded.m_entries.size() == 3 && decoded.m_entries[0].name == std::string("a\0b", 3)
          && decoded.m_entries[0].mapSize == 65534 && decoded.m_currentMap == 65535,
          "rotation decoder preserves embedded bytes and unsigned current index, ignoring size");
    // ELF 0x08061C9E/0x08061CA9 and 0x08061EFE/0x08061F09 zero-extend the size
    // before unsigned ostream insertion in both listing forms.
    check(decoded.formatListForConsole(true).find(" cq 65534\n") != std::string::npos &&
          decoded.formatListForConsole(false).find(" cq 65534\n") != std::string::npos,
          "rotation listings print high map sizes unsigned");
    delete[] maps.m_dataBlock;
    maps.m_dataBlock = nullptr;
}

void filenames()
{
    std::string path = "Az09_./\\ :?*-\t\n";
    convertToValidFilename(&path);
    check(path == "Az09_./\\_______", "filename character whitelist");
    std::string empty;
    convertToValidFilename(&empty);
    check(empty.empty(), "empty filename");
    std::string embedded("a\0b", 3);
    convertToValidFilename(&embedded);
    check(embedded == "a_b", "embedded NUL is sanitized");
    check(makeFilename("stats/run-") == "stats/run_3153_machine_name_2005_06_21_12_34_56.bin", "binary filename exact format");
    check(makePerfFilename("") == "3153_machine_name_2005_06_21_12_34_56", "performance filename omits extension");
    check(filenameSystemInfo.nameReads == 2 && filenameSystemInfo.timeReads == 2, "filename builders read both system fields once");
}

void inputNames()
{
    for (int i = 0; i <= static_cast<int>(io::GINone); ++i) {
        const io::GameInputMap expected = static_cast<io::GameInputMap>(i);
        std::ostringstream name;
        name << expected;
        const std::string narrow = name.str();
        std::wistringstream stream(std::wstring(narrow.begin(), narrow.end()));
        io::GameInputMap parsed = io::GINone;
        stream >> parsed;
        check(parsed == expected, "every printed game-input name parses from wide text");
    }
    const std::pair<const wchar_t*, io::GameInputMap> cases[] = {
        {L"GIMenu", io::GIMenu}, {L"GIScript12", io::GIScript12}, {L"0", io::GIMenu},
        {L"1x", io::GIToggleConsole}, {L"+1", io::GIToggleConsole}, {L"01", io::GIToggleConsole},
        {L"001", io::GINone}, {L"gimenu", io::GINone}, {L"GINumInput", io::GINone},
        {L"GINone", io::GINone}, {L"unknown", io::GINone}, {L"99", io::GINone}};
    for (const auto& item : cases) {
        std::wistringstream stream(item.first);
        io::GameInputMap input = io::GIQuit;
        stream >> input;
        check(input == item.second, "wide input name and two-character numeric normalization");
    }
    std::wistringstream failed;
    io::GameInputMap input = io::GIQuit;
    failed >> input;
    check(failed.fail() && input == io::GINone, "failed extraction writes sentinel");
}
}

int main()
{
    history();
    rotation();
    filenames();
    inputNames();
    BF2FrameInterpolator frame;
    frame.setExtrapolateFrame(false);
    frame.interpolateObjectStates(1.0f, 2.0f);
    check(frame.m_enabled && frame.m_ticks == 0 && frame.m_fraction == 0.0f
          && frame.m_objects.empty() && frame.m_entries.empty(), "dedicated interpolation entry points leave state unchanged");
    frame.postRender();
    std::printf("game_misc_runtime: %d failures\n", failures);
    return failures ? 1 : 0;
}
