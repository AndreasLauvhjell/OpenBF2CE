// [TEMP] [CHOSEN, not recovered] Synthetic tokens, filenames and asynchronous completion tokens.
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>
#include "../BF2/IO/Tokenizer.h"
#include "../BF2/IO/Stream/AsyncMultiStreamer.h"
#include "../BF2/IO/File/Crc32.h"
#include "../BF2/IO/File/FileManager.h"
#include "../BF2/Core/LoadStat.h"

// Keep the original TU-local helpers visible without adding a production access API.
#include "../BF2/Game/ModInfo.cpp"
#define convertToValidFilename logFilenameFilter
#include "../BF2/Game/Main/BF2Log.cpp"
#undef convertToValidFilename

namespace dice { namespace hfe {
System* g_system = 0;
} }

using namespace dice::hfe;
static int failures;
static void check(bool ok, const char* name)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
}

struct Completion : io::IAsyncResult
{
    int refs = 1;
    bool complete = false;
    int& destroyed;
    explicit Completion(int& count) : destroyed(count) {}
    void addRef() override { ++refs; }
    int getRef() override { return refs; }
    int release() override {
        const int count = --refs;
        if (!count) { ++destroyed; delete this; }
        return count;
    }
    void* queryInterface(unsigned int) const override { return 0; }
    bool isCompleted() override { return complete; }
    bool wait(int) override { return complete; }
};

struct AsyncObserver : io::IAsyncStream
{
    int refs = 1, destroyed = 0;
    bool synchronous = false, failBegin = false;
    Completion* pending = 0;
    std::vector<std::string> calls;
    void* buffer = 0;
    unsigned int offset = 0, size = 0;
    void addRef() override { ++refs; }
    int getRef() override { return refs; }
    int release() override { return --refs; }
    void* queryInterface(unsigned int) const override { return 0; }
    unsigned int read(void*, unsigned int) override { std::abort(); }
    unsigned int write(const void*, unsigned int) override { std::abort(); }
    int skip(unsigned int) override { std::abort(); }
    int getAvailableBytes() override { std::abort(); }
    io::IStream* clone() override { std::abort(); }
    bool canRead() override { return true; }
    bool canWrite() override { return true; }
    io::IAsyncResult* begin(const void* data, unsigned int at, unsigned int count) {
        buffer = const_cast<void*>(data); offset = at; size = count;
        if (failBegin) return 0;
        pending = new Completion(destroyed);
        pending->complete = synchronous;
        return pending;
    }
    io::IAsyncResult* beginRead(void* data, unsigned int at, unsigned int count) override {
        calls.push_back("beginRead"); return begin(data, at, count);
    }
    unsigned int endRead(io::IAsyncResult* result) override {
        check(result == pending, "read completion identity"); calls.push_back("endRead"); return size - 1;
    }
    io::IAsyncResult* beginWrite(const void* data, unsigned int at, unsigned int count) override {
        calls.push_back("beginWrite"); return begin(data, at, count);
    }
    unsigned int endWrite(io::IAsyncResult* result) override {
        check(result == pending, "write completion identity"); calls.push_back("endWrite"); return size;
    }
};

static void asyncChecks()
{
    AsyncObserver stream;
    char first[8] = {}, second[9] = {};
    {
        io::AsyncMultiStream batch(&stream);
        check(stream.refs == 2, "stream retained");
        check(!batch.isCompleted() && !batch.start() && !batch.wait(0), "empty batch state");
        check(batch.addRead(first, 13, sizeof(first)) == 0, "first read index");
        check(batch.addWrite(second, 29, sizeof(second)) == 1, "write index");
        check(batch.getNumOps() == 2 && batch.getBytesTransferred(0) == 0, "queued bookkeeping");
        check(batch.start(), "batch starts");
        check(stream.buffer == first && stream.offset == 13 && stream.size == 8, "read argument order");
        check(!batch.isCompleted() && !batch.isOpCompleted(0), "incomplete read");
        check(batch.addRead(first, 0, 1) == -1 && batch.addWrite(second, 0, 1) == -1,
              "started batch refuses new operations");
        batch.update();
        check(stream.calls.size() == 1, "incomplete operation is not ended");
        stream.pending->complete = true;
        check(batch.isOpCompleted(0), "completed token is polled");
        batch.update();
        check(batch.getBytesTransferred(0) == 7, "short read byte count");
        check(stream.buffer == second && stream.offset == 29 && stream.size == 9, "write argument order");
        stream.pending->complete = true;
        batch.update();
        check(batch.isCompleted() && batch.getBytesTransferred(1) == 9 && !batch.wait(-1), "completed bookkeeping");
        check(stream.calls == std::vector<std::string>({"beginRead", "endRead", "beginWrite", "endWrite"}),
              "serial completion order");
        check(stream.destroyed == 0, "tokens retained after completion");
        check(batch.start(), "restart is allowed");
        check(stream.destroyed == 1, "restart releases previous first token");
    }
    check(stream.refs == 1 && stream.destroyed == 3, "batch releases stream and all token references");
    stream.calls.clear(); stream.synchronous = true;
    {
        io::AsyncMultiStream batch(&stream);
        batch.addRead(first, 0, 8); batch.addWrite(second, 0, 9);
        check(batch.start() && batch.isCompleted(), "synchronous completion chains immediately");
    }
    stream.failBegin = true;
    {
        io::AsyncMultiStream batch(&stream);
        batch.addRead(first, 0, 8);
        check(batch.start() && batch.isCompleted() && batch.getBytesTransferred(0) == 0,
              "failed begin still marks the nonempty batch started and complete");
    }
    io::AsyncMultiStreamer manager;
    io::IAsyncMultiStream* batch = manager.beginMultiStream(&stream);
    check(!manager.endMultiStream(batch) && batch->getRef() == 1, "manager removes without releasing or success");
    batch->release();
}

static void tokenChecks()
{
    Tokenizer scanner;
    const char text[] = "- 12 . 75 tail + 42 end nonsense 16777217 . 0 stop";
    check(scanner.init(text, sizeof(text) - 1), "scan numeric input");
    Token token = scanner.token(0);
    check(Tokenizer::getNumber(token) == -12.75f && token.text == "tail", "signed decimal consumption");
    ++token;
    check(Tokenizer::getIntNumber(token) == 42 && token.text == "end", "signed integer consumption");
    ++token;
    check(Tokenizer::getIntNumber(token) == 0 && token.text == "16777217", "invalid integer still consumes");
    check(Tokenizer::getNumber(token) == 16777216.0f && token.text == "stop", "number returns float precision");
    const char fraction[] = ". 5 tail";
    scanner.init(fraction, sizeof(fraction) - 1);
    token = scanner.token(0);
    check(Tokenizer::getNumber(token) == 0.0f && token.text == "5", "leading decimal token is not combined");
}

static void crcChecks()
{
    unsigned char digits[] = "123456789";
    unsigned int checksum = 123;
    io::Crc32::crc32(&checksum, digits, 9);
    check(checksum == 0xFC891918u, "CRC-32/BZIP2 check vector");
    io::Crc32::crc32(&checksum, 0, 0);
    check(checksum == 0, "zero-length CRC");
    io::Crc32::crc32(&checksum, 0, -1);
    check(checksum == 0, "negative-length CRC");
    { io::Crc32 owner; }
    io::Crc32::crc32(&checksum, digits, 9);
    check(checksum == 0xFC891918u, "CRC table reinitializes after destruction");
    io::Crc32::initCrc32();
    io::Crc32::crc32(&checksum, digits, 9);
    check(checksum == 0xFC891918u, "explicit initialization reuses table");
    { io::Crc32 owner; }
}

static void formattingChecks()
{
    check(makeDirName("a_server.zip/b_client.zip") == "a_server.zip/b", "client suffix has precedence");
    check(makeDirName("a_server.zip.extra") == "a" && makeDirName("plain") == "plain", "archive name prefix");
    check(makeDirName("A_CLIENT.ZIP") == "A_CLIENT.ZIP", "archive suffix is case sensitive");
    std::string file = "azAZ09_. /\\:*-";
    logFilenameFilter(&file);
    check(file == "azAZ09_._/\\___", "filename character filter");
    LoadStat stats;
    check(stats.report() == "LoadStat report\nNumberOfNonLinearJumps:0", "load report format");
    stats.m_unknown30 = -7;
    check(stats.report() == "LoadStat report\nNumberOfNonLinearJumps:-7", "load report signed counter");
    const double saved = stats.getSecondsBetweenCallbacks();
    stats.setSecondsBetweenCallbacks(0.125);
    check(loadStat->getSecondsBetweenCallbacks() == 0.125, "callback interval shared across instances");
    stats.setSecondsBetweenCallbacks(saved);
    std::ostringstream modes; modes << io::FRM_Any << '/' << io::FRM_ArchivesOnly << static_cast<io::FileResolveMode>(2);
    check(modes.str() == "FRM_Any/FRM_ArchivesOnly", "resolve mode formatting and unknown mode");
}

int main()
{
    asyncChecks(); tokenChecks(); crcChecks(); formattingChecks();
    std::printf("server helper checks: %d failures\n", failures);
    return failures ? 1 : 0;
}
