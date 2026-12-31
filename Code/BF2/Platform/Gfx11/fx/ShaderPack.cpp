// [CHOSEN, not recovered] See ShaderPack.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ShaderPack.h"
#include "Sm5Compiler.h"
#include "../rhi/RhiPipelineAhead.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

namespace bf2gfx11 {
namespace {

using bf2fx::Bytes;

const char kMagic[8] = { 'B', 'F', '2', 'S', 'H', 'P', 'K', '1' };
const char kFileName[] = "openbf2-shaders.pack";
const size_t kBlockBytes = 2u * 1024u * 1024u;
const uint32_t kMostBlockBytes = 64u * 1024u * 1024u;          // a larger one is a damaged table
const size_t kOpenBlocks = sizeof(void*) == 8 ? 16 : 4;        // unpacked blocks that stay in memory
const char* const kLists[] = { "links.txt", "effects.txt", "used.txt", "built.txt", "pipelines.txt" };      // new ones at the end: a pack names them by number

enum Kind : uint32_t { Shader = 0, Bad = 1, List = 2 };

struct Header {
    char magic[8];
    uint32_t blocks, entries;
    uint64_t tables;            // where the entries begin; the block table follows them
    uint64_t check;             // of both tables
};
struct Block {
    uint64_t at;
    uint32_t packed, size;
    uint64_t check;             // of the packed bytes
};
struct Entry {
    uint64_t a, b;              // the name; for a list its number and 0
    uint32_t kind, block, at, size;
};
static_assert(sizeof(Header) == 32 && sizeof(Block) == 24 && sizeof(Entry) == 32, "they are written as they are in memory");

bool before(const Entry& l, const Entry& r)
{
    return l.a != r.a ? l.a < r.a : l.b != r.b ? l.b < r.b : l.kind < r.kind;
}

uint64_t checkSum(const uint8_t* data, size_t size, uint64_t sum = 14695981039346656037ull)
{
    for (; size >= 8; data += 8, size -= 8) {
        uint64_t word;
        std::memcpy(&word, data, 8);
        sum = (sum ^ word) * 1099511628211ull;
        sum ^= sum >> 32;
    }
    for (; size; ++data, --size) sum = (sum ^ *data) * 1099511628211ull;
    return sum;
}

// "007a...25e25.dxbc" or the same with ".bad"
bool parseName(const char* name, Entry& entry)
{
    uint64_t part[2] = {};
    for (int i = 0; i < 32; ++i) {
        const char c = name[i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0) return false;
        part[i / 16] = part[i / 16] << 4 | static_cast<uint64_t>(digit);
    }
    entry.a = part[0];
    entry.b = part[1];
    if (!std::strcmp(name + 32, ".dxbc")) entry.kind = Shader;
    else if (!std::strcmp(name + 32, ".dxbc.bad")) entry.kind = Bad;
    else return false;
    return true;
}

// An open pack. Its members do not change after open(), but for the unpacked blocks.
class Pack {
public:
    ~Pack()
    {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
    }

    bool open(const std::string& path, std::string& error)
    {
        file_ = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        LARGE_INTEGER size = {};
        if (file_ == INVALID_HANDLE_VALUE || !GetFileSizeEx(file_, &size)) { error = "cannot be opened"; return false; }
        const uint64_t bytes = static_cast<uint64_t>(size.QuadPart);
        if (bytes < sizeof(Header) || bytes > 0x40000000u) { error = "has a wrong size"; return false; }
        mapping_ = CreateFileMappingA(file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
        data_ = mapping_ ? static_cast<const uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0)) : nullptr;
        if (!data_) { error = "cannot be mapped"; return false; }
        Header header;
        std::memcpy(&header, data_, sizeof header);
        const uint64_t tables = uint64_t(header.entries) * sizeof(Entry) + uint64_t(header.blocks) * sizeof(Block);
        if (std::memcmp(header.magic, kMagic, sizeof kMagic) || header.tables > bytes || tables != bytes - header.tables ||
            checkSum(data_ + header.tables, static_cast<size_t>(tables)) != header.check) {
            error = "is no shader pack, or it is not complete";
            return false;
        }
        entries_.resize(header.entries);
        blocks_.resize(header.blocks);
        if (header.entries) std::memcpy(entries_.data(), data_ + header.tables, entries_.size() * sizeof(Entry));
        if (header.blocks) std::memcpy(blocks_.data(), data_ + header.tables + entries_.size() * sizeof(Entry), blocks_.size() * sizeof(Block));
        for (const Block& b : blocks_)
            if (b.at > header.tables || b.packed > header.tables - b.at || b.size > kMostBlockBytes) { error = "has a wrong block"; return false; }
        for (const Entry& e : entries_)
            if (e.block >= blocks_.size() || e.at > blocks_[e.block].size || e.size > blocks_[e.block].size - e.at) { error = "has a wrong entry"; return false; }
        return true;
    }

    bool read(const Entry& wanted, Bytes& out)
    {
        const auto found = std::lower_bound(entries_.begin(), entries_.end(), wanted, before);
        if (found == entries_.end() || before(wanted, *found)) return false;
        const std::shared_ptr<const Bytes> block = unpacked(found->block);
        if (!block) return false;
        out.assign(block->begin() + found->at, block->begin() + found->at + found->size);
        return true;
    }

    size_t shaders() const { return static_cast<size_t>(std::count_if(entries_.begin(), entries_.end(), [](const Entry& e) { return e.kind == Shader; })); }
    const std::vector<Entry>& entries() const { return entries_; }

private:
    std::shared_ptr<const Bytes> unpacked(uint32_t number)
    {
        std::shared_ptr<Slot> slot;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto found = std::find_if(open_.begin(), open_.end(), [&](const std::shared_ptr<Slot>& s) { return s->number == number; });
            if (found != open_.end()) open_.splice(open_.begin(), open_, found);
            else {
                open_.push_front(std::make_shared<Slot>());
                open_.front()->number = number;
                if (open_.size() > kOpenBlocks) open_.pop_back();      // a thread that reads it keeps it
            }
            slot = open_.front();
        }
        // the first thread unpacks it, the others wait for that block only
        std::lock_guard<std::mutex> lock(slot->mutex);
        if (!slot->tried) {
            slot->tried = true;
            const Block& b = blocks_[number];
            const auto bytes = std::make_shared<Bytes>(b.size);
            if (checkSum(data_ + b.at, b.packed) == b.check && unpackBytes(data_ + b.at, b.packed, bytes->data(), bytes->size())) slot->bytes = bytes;
        }
        return slot->bytes;
    }

    struct Slot {
        uint32_t number = 0;
        std::mutex mutex;                       // guards the two below
        bool tried = false;
        std::shared_ptr<const Bytes> bytes;
    };

    HANDLE file_ = INVALID_HANDLE_VALUE, mapping_ = nullptr;
    const uint8_t* data_ = nullptr;
    std::vector<Entry> entries_;                // sorted with before()
    std::vector<Block> blocks_;
    std::mutex mutex_;                          // guards open_
    std::list<std::shared_ptr<Slot>> open_;     // the one used last is the first
};

// Never destroyed: a thread may still compile while the process ends.
struct State {
    std::mutex mutex;                           // guards all below
    std::shared_ptr<Pack> pack;
    std::string wanted;                         // the file of the mod
    std::set<std::string> used;                 // BF2_SHADER_PACKMAKE
    size_t written = 0;                         // of `used`, in the last file
};
State& state() { static State& s = *new State; return s; }

std::shared_ptr<Pack> pack()
{
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.pack;
}

int makeMode()
{
    static const int mode = [] {
        const char* const v = std::getenv("BF2_SHADER_PACKMAKE");
        return v && v[0] >= '1' && v[0] <= '3' ? v[0] - '0' : 0;
    }();
    return mode;
}

bool readWhole(const std::string& path, Bytes& out)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    out.assign((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return true;
}

void eachLine(const Bytes& text, const std::function<void(const std::string&)>& take)
{
    std::istringstream lines(std::string(text.begin(), text.end()));
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) take(line);
    }
}

Entry listEntry(size_t number)
{
    Entry e = {};
    e.a = number;
    e.kind = List;
    return e;
}

void putNumber(Bytes& out, size_t value)
{
    for (; value > 127; value >>= 7) out.push_back(static_cast<uint8_t>(value | 128));
    out.push_back(static_cast<uint8_t>(value));
}

bool takeNumber(const uint8_t*& at, const uint8_t* end, size_t& value)
{
    value = 0;
    for (unsigned shift = 0; at < end && shift < 32; shift += 7) {
        const uint8_t c = *at++;
        value |= static_cast<size_t>(c & 127) << shift;
        if (c < 128) return true;
    }
    return false;
}

} // namespace

// The packed form is a row of: number of plain bytes, the plain bytes, length of a copy, its distance back. The last one ends after the plain bytes.
void packBytes(const Bytes& in, Bytes& out)
{
    const unsigned kBits = 18, kTries = 32;
    const size_t kShortest = 8, size = in.size();
    std::vector<uint32_t> head(size_t(1) << kBits, 0), previous(size + 1, 0);      // places + 1
    const auto slot = [&](size_t at) {
        uint64_t word;
        std::memcpy(&word, &in[at], 8);
        return static_cast<size_t>((word * 0x9E3779B97F4A7C15ull) >> (64 - kBits));
    };
    out.clear();
    size_t plain = 0;
    for (size_t at = 0; at < size;) {
        size_t length = 0, from = 0;
        if (at + kShortest <= size) {
            uint32_t next = head[slot(at)];
            for (unsigned i = 0; next && i < kTries; ++i, next = previous[next]) {
                const size_t candidate = next - 1;
                size_t n = 0;
                while (at + n < size && in[candidate + n] == in[at + n]) ++n;
                if (n > length) { length = n; from = candidate; }
            }
        }
        const size_t end = length >= kShortest ? at + length : at + 1;
        if (length >= kShortest) {
            putNumber(out, at - plain);
            out.insert(out.end(), in.begin() + plain, in.begin() + at);
            putNumber(out, length);
            putNumber(out, at - from);
            plain = end;
        }
        for (; at < end; ++at) {
            if (at + kShortest > size) continue;
            uint32_t& first = head[slot(at)];
            previous[at + 1] = first;
            first = static_cast<uint32_t>(at + 1);
        }
    }
    putNumber(out, size - plain);
    out.insert(out.end(), in.begin() + plain, in.end());
}

bool unpackBytes(const uint8_t* at, size_t size, uint8_t* out, size_t outSize)
{
    const uint8_t* const end = at + size;
    for (size_t to = 0;;) {
        size_t plain, length, distance;
        if (!takeNumber(at, end, plain) || plain > static_cast<size_t>(end - at) || plain > outSize - to) return false;
        if (plain) std::memcpy(out + to, at, plain);
        at += plain;
        to += plain;
        if (at == end) return to == outSize;
        if (!takeNumber(at, end, length) || !takeNumber(at, end, distance) || !distance || distance > to || length > outSize - to) return false;
        if (distance >= length) std::memcpy(out + to, out + to - distance, length);
        else for (size_t i = 0; i < length; ++i) out[to + i] = out[to + i - distance];      // the copy reads what it writes
        to += length;
    }
}

bool openShaderPack(const std::string& path, std::string& error)
{
    const auto opened = std::make_shared<Pack>();
    const bool ok = opened->open(path, error);
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.pack = ok ? opened : nullptr;
    return ok;
}

std::string openModShaderPack(const std::string& modFolder)
{
    const char* const named = std::getenv("BF2_SHADER_PACK");
    const bool none = named && !std::strcmp(named, "0");
    const std::string path = named && *named && !none ? std::string(named) : modFolder.empty() ? std::string() : modFolder + "/" + kFileName;
    if (path.empty() || !hasShaderCache()) return std::string();
    {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.wanted == path) return std::string();
        s.wanted = path;
    }
    if (none) return "BF2_SHADER_PACK=0: no pack is read";
    if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) return "there is no " + path + ": this computer compiles the shaders itself";
    std::string error;
    if (openShaderPack(path, error)) return path + ": " + std::to_string(pack()->shaders()) + " shaders";
    return path + " " + error + ": this computer compiles the shaders itself";
}

bool readPacked(const char* fileName, Bytes& data)
{
    Entry wanted = {};
    const std::shared_ptr<Pack> open = pack();
    return open && parseName(fileName, wanted) && open->read(wanted, data);
}

void packedLines(const char* list, const std::function<void(const std::string&)>& take)
{
    const std::shared_ptr<Pack> open = pack();
    if (!open) return;
    for (size_t i = 0; i < sizeof kLists / sizeof *kLists; ++i) {
        Bytes text;
        if (!std::strcmp(kLists[i], list) && open->read(listEntry(i), text)) eachLine(text, take);
    }
}

bool makesShaderPack() { return makeMode() != 0; }
bool packsOwnSettingsOnly() { return makeMode() == 3; }

void notePacked(const std::string& fileName)
{
    if (!makeMode()) return;
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.used.insert(fileName);
}

bool notedPacked(const std::string& fileName)
{
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.used.count(fileName) != 0;
}

size_t notedSincePack()
{
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.used.size() - s.written;
}

std::string writeShaderPack()
{
    std::string path;
    {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        path = s.wanted;
    }
    return path.empty() ? std::string("the folder of the mod is not known, no pack is written") : writeShaderPack(path, shaderCacheFolder());
}

std::string writeShaderPack(const std::string& path, const std::string& store)
{
    std::shared_ptr<Pack> old = pack();
    std::set<std::string> used;
    {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        used = s.used;
        s.written = used.size();
    }
    struct Item { Entry entry; Bytes data; };
    std::vector<Item> items;
    std::set<std::string> built;
    unsigned missing = 0;
    for (const std::string& name : used) {
        Item item = {};
        if (!name.compare(0, 6, "built ")) built.insert(name.substr(6));
        if (!parseName(name.c_str(), item.entry)) continue;
        if (readWhole(store + "\\" + name, item.data) || (old && old->read(item.entry, item.data))) items.push_back(std::move(item));
        else ++missing;
    }
    if (makeMode() == 2 && old)
        for (const Entry& e : old->entries()) {
            char name[48];
            std::snprintf(name, sizeof name, "%016llx%016llx.dxbc%s", static_cast<unsigned long long>(e.a), static_cast<unsigned long long>(e.b), e.kind == Bad ? ".bad" : "");
            if (e.kind == List || used.count(name)) continue;
            Item item = {};
            item.entry = e;
            if (old->read(e, item.data)) items.push_back(std::move(item));
        }
    if (items.empty()) return "nothing to write";
    const size_t shaders = items.size();
    std::set<std::pair<uint64_t, uint64_t>> sums;                           // the checksums of the shaders in this pack
    for (const Item& item : items) {
        uint64_t sum[2];
        bf2rhi::shaderChecksum(item.data.data(), item.data.size(), sum);
        if (sum[0] | sum[1]) sums.insert({ sum[0], sum[1] });
    }
    size_t pipelines = 0;
    for (size_t i = 0; i < sizeof kLists / sizeof *kLists; ++i) {
        if (!std::strcmp(kLists[i], "pipelines.txt")) {                     // made from pipelines.bin: only the pipelines whose two shaders go into this pack
            std::set<std::string> lines;
            const auto take = [&](const std::string& line) {
                uint64_t vertex[2], pixel[2];
                if (bf2rhi::pipelineLineShaders(line, vertex, pixel) && sums.count({ vertex[0], vertex[1] }) && sums.count({ pixel[0], pixel[1] })) lines.insert(line);
            };
            packedLines(kLists[i], take);
            bf2rhi::pipelineLines(store + "\\pipelines.bin", take);
            pipelines = lines.size();
            Item item = {};
            item.entry = listEntry(i);
            for (const std::string& line : lines) {
                item.data.insert(item.data.end(), line.begin(), line.end());
                item.data.push_back('\n');
            }
            items.push_back(std::move(item));
            continue;
        }
        const bool ofEffects = !std::strcmp(kLists[i], "built.txt");        // the store has those of earlier shader versions too
        std::set<std::string> lines;
        if (ofEffects) lines = built;
        if (!ofEffects || makeMode() == 2) packedLines(kLists[i], [&](const std::string& line) { lines.insert(line); });
        Item item = {};
        if (!ofEffects && readWhole(store + "\\" + kLists[i], item.data)) eachLine(item.data, [&](const std::string& line) { lines.insert(line); });
        item.entry = listEntry(i);
        item.data.clear();
        for (const std::string& line : lines) {
            item.data.insert(item.data.end(), line.begin(), line.end());
            item.data.push_back('\n');
        }
        items.push_back(std::move(item));
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& l, const Item& r) { return l.data.size() < r.data.size(); });

    const std::string temporary = path + ".new";
    Header header = {};
    std::vector<Block> blocks;
    std::vector<Entry> entries;
    uint64_t at = sizeof header, whole = 0;
    {
        std::ofstream file(temporary, std::ios::binary);
        file.write(reinterpret_cast<const char*>(&header), sizeof header);
        for (size_t i = 0; i < items.size();) {
            Bytes data, packed;
            for (; i < items.size() && (data.empty() || data.size() + items[i].data.size() <= kBlockBytes); ++i) {
                Entry e = items[i].entry;
                e.block = static_cast<uint32_t>(blocks.size());
                e.at = static_cast<uint32_t>(data.size());
                e.size = static_cast<uint32_t>(items[i].data.size());
                entries.push_back(e);
                data.insert(data.end(), items[i].data.begin(), items[i].data.end());
                Bytes().swap(items[i].data);
            }
            packBytes(data, packed);
            blocks.push_back({ at, static_cast<uint32_t>(packed.size()), static_cast<uint32_t>(data.size()), checkSum(packed.data(), packed.size()) });
            file.write(reinterpret_cast<const char*>(packed.data()), static_cast<std::streamsize>(packed.size()));
            at += packed.size();
            whole += data.size();
        }
        std::sort(entries.begin(), entries.end(), before);
        Bytes tables(entries.size() * sizeof(Entry) + blocks.size() * sizeof(Block));
        std::memcpy(tables.data(), entries.data(), entries.size() * sizeof(Entry));
        std::memcpy(tables.data() + entries.size() * sizeof(Entry), blocks.data(), blocks.size() * sizeof(Block));
        std::memcpy(header.magic, kMagic, sizeof kMagic);
        header.blocks = static_cast<uint32_t>(blocks.size());
        header.entries = static_cast<uint32_t>(entries.size());
        header.tables = at;
        header.check = checkSum(tables.data(), tables.size());
        file.write(reinterpret_cast<const char*>(tables.data()), static_cast<std::streamsize>(tables.size()));
        file.seekp(0);
        file.write(reinterpret_cast<const char*>(&header), sizeof header);
        file.close();
        if (!file) {
            DeleteFileA(temporary.c_str());
            return path + " cannot be written";
        }
    }
    // An open pack cannot be replaced while it is mapped: close it, and open the new one.
    {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        s.pack.reset();
    }
    old.reset();
    const bool moved = MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    std::string error;
    openShaderPack(path, error);
    char text[256];
    std::snprintf(text, sizeof text, "%s: %u shaders, %u pipelines, %.1f MB, %.1f MB without packing; %u named but not in the store%s",
                  moved ? path.c_str() : temporary.c_str(), static_cast<unsigned>(shaders), static_cast<unsigned>(pipelines), double(at) / 1048576.0, double(whole) / 1048576.0, missing,
                  moved ? "" : " (the old pack is in use, rename this one)");
    return text;
}

} // namespace bf2gfx11
