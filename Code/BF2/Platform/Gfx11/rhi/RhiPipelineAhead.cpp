// [CHOSEN, not recovered] See RhiPipelineAhead.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "RhiPipelineAhead.h"
#include "SlowFrame.h"
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>

namespace bf2rhi {
namespace {

const char kMagic[8] = { 'B', 'F', '2', 'P', 'I', 'P', 'E', '1' };   // a change of describe() needs another number
const size_t kPairBytes = 4 * sizeof(uint64_t);
const size_t kMostRecords = 32768, kMostRecordBytes = 2048;

// One order of the fields for writing and reading. Single values only: whole structs would put their padding into the record.
struct Writer {
    std::string& out;
    template<class T> void operator()(const T& value) { out.append(reinterpret_cast<const char*>(&value), sizeof value); }
};
struct Reader {
    const std::string& in;
    size_t at;
    bool ok;
    template<class T> void operator()(T& value)
    {
        if (!ok || in.size() - at < sizeof value) { ok = false; return; }
        std::memcpy(&value, in.data() + at, sizeof value);
        at += sizeof value;
    }
};

template<class Ar, class F> void face(Ar& ar, F& f) { ar(f.fail); ar(f.depthFail); ar(f.pass); ar(f.compare); }

// Everything but the shaders and the vertex elements.
template<class Ar, class D> void describe(Ar& ar, D& d)
{
    ar(d.topology);
    ar(d.raster.cull); ar(d.raster.fill); ar(d.raster.scissor); ar(d.raster.depthBias); ar(d.raster.slopeBias);
    ar(d.depth.test); ar(d.depth.write); ar(d.depth.compare); ar(d.depth.stencil); ar(d.depth.readMask); ar(d.depth.writeMask);
    face(ar, d.depth.front); face(ar, d.depth.back);
    ar(d.blend.enable); ar(d.blend.src); ar(d.blend.dst); ar(d.blend.srcAlpha); ar(d.blend.dstAlpha);
    ar(d.blend.op); ar(d.blend.opAlpha);
    for (int i = 0; i < 4; ++i) ar(d.blend.writeMask[i]);
    ar(d.blend.alphaToCoverage);
    for (int i = 0; i < 4; ++i) ar(d.colorFormats[i]);
    ar(d.depthFormat);
    ar(d.samples);
}

std::string pairOf(const uint64_t vertex[2], const uint64_t pixel[2])
{
    std::string out;
    Writer w{ out };
    w(vertex[0]); w(vertex[1]); w(pixel[0]); w(pixel[1]);
    return out;
}

// Empty when a shader has no checksum.
std::string recordOf(const PipelineDesc& d)
{
    static const uint64_t none[2] = { 0, 0 };
    if (!d.vertex || !(d.vertex->content[0] | d.vertex->content[1])) return std::string();
    if (d.pixel && !(d.pixel->content[0] | d.pixel->content[1])) return std::string();
    std::string out = pairOf(d.vertex->content, d.pixel ? d.pixel->content : none);
    Writer w{ out };
    describe(w, d);
    w(static_cast<uint32_t>(d.elements.size()));
    for (const VertexElement& e : d.elements) {
        out += e.semantic;
        out += '\0';
        w(e.semanticIndex); w(e.stream); w(e.offset); w(e.format);
    }
    return out;
}

bool readRecord(const std::string& record, PipelineDesc& d)
{
    Reader r{ record, kPairBytes, record.size() > kPairBytes };
    describe(r, d);
    uint32_t count = 0;
    r(count);
    if (!r.ok || count > 64) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const size_t end = record.find('\0', r.at);
        if (end == std::string::npos) return false;
        VertexElement e = {};
        e.semantic = semanticName(record.substr(r.at, end - r.at));
        r.at = end + 1;
        r(e.semanticIndex); r(e.stream); r(e.offset); r(e.format);
        if (!r.ok) return false;
        d.elements.push_back(e);
    }
    return r.at == record.size();
}

uint64_t sumOf(const std::string& record)
{
    uint64_t a = 14695981039346656037ull;
    for (unsigned char c : record) a = (a ^ c) * 1099511628211ull;
    return a;
}

// size, checksum, bytes
void append(std::ofstream& file, const std::string& record)
{
    const uint32_t size = static_cast<uint32_t>(record.size());
    const uint64_t sum = sumOf(record);
    std::string whole(reinterpret_cast<const char*>(&size), sizeof size);
    whole.append(reinterpret_cast<const char*>(&sum), sizeof sum);
    whole += record;
    file.write(whole.data(), static_cast<std::streamsize>(whole.size()));
}

// Calls `take` for each record. False: new, of another version, or cut off by a killed game.
template<class F> bool eachRecord(const std::string& path, const F& take)
{
    std::string all;
    {
        std::ifstream file(path, std::ios::binary);
        if (file) all.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    size_t at = sizeof kMagic;
    if (all.size() < at || std::memcmp(all.data(), kMagic, at) != 0) return false;
    while (at < all.size()) {
        uint32_t size = 0;
        uint64_t sum = 0;
        if (all.size() - at < sizeof size + sizeof sum) return false;
        std::memcpy(&size, all.data() + at, sizeof size);
        std::memcpy(&sum, all.data() + at + sizeof size, sizeof sum);
        at += sizeof size + sizeof sum;
        if (size <= kPairBytes || size > kMostRecordBytes || size > all.size() - at) return false;
        const std::string record = all.substr(at, size);
        if (sumOf(record) != sum) return false;
        take(record);
        at += size;
    }
    return true;
}

// A line of pipelines.txt: the version, a space, the record in hexadecimal digits.
std::string lineOf(const std::string& record)
{
    static const char digits[] = "0123456789abcdef";
    std::string out(kMagic, sizeof kMagic);
    out += ' ';
    for (const unsigned char c : record) { out += digits[c >> 4]; out += digits[c & 15]; }
    return out;
}

// Empty: no line of this version.
std::string recordOfLine(const std::string& line)
{
    const size_t begin = sizeof kMagic + 1;
    if (line.size() <= begin + 2 * kPairBytes || line.size() > begin + 2 * kMostRecordBytes || (line.size() - begin) % 2 || line.compare(0, sizeof kMagic, kMagic, sizeof kMagic) != 0) return std::string();
    std::string out;
    out.reserve((line.size() - begin) / 2);
    int high = -1;
    for (size_t i = begin; i < line.size(); ++i) {
        const char c = line[i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0) return std::string();
        if (high < 0) high = digit;
        else { out += static_cast<char>(high << 4 | digit); high = -1; }
    }
    return out;
}

} // namespace

const char* semanticName(const std::string& name)
{
    static std::mutex& mutex = *new std::mutex;
    static std::set<std::string>& names = *new std::set<std::string>;
    std::lock_guard<std::mutex> lock(mutex);
    return names.insert(name).first->c_str();
}

void pipelineLines(const std::string& file, const std::function<void(const std::string&)>& take)
{
    eachRecord(file, [&](const std::string& record) { take(lineOf(record)); });
}

bool pipelineLineShaders(const std::string& line, uint64_t vertex[2], uint64_t pixel[2])
{
    const std::string record = recordOfLine(line);
    if (record.empty()) return false;
    std::memcpy(vertex, record.data(), 2 * sizeof(uint64_t));
    std::memcpy(pixel, record.data() + 2 * sizeof(uint64_t), 2 * sizeof(uint64_t));
    return true;
}

void shaderChecksum(const void* bytecode, size_t size, uint64_t out[2])
{
    out[0] = out[1] = 0;
    if (!bytecode || size < 32 || std::memcmp(bytecode, "DXBC", 4) != 0) return;
    std::memcpy(out, static_cast<const uint8_t*>(bytecode) + 4, 16);
}

bool PipelineAhead::wanted()
{
    static const bool on = [] { const char* const v = std::getenv("BF2_DX12_PIPEAHEAD"); return !v || v[0] != '0'; }();
    return on;
}

void PipelineAhead::load()
{
    if (read_) return;
    read_ = true;
    const auto take = [this](const std::string& record) {
        if (known_.insert(record).second) index(record);
    };
    if (!file_.empty() && !eachRecord(file_, take)) {
        // written again with what could be read
        std::ofstream file(file_, std::ios::binary | std::ios::trunc);
        file.write(kMagic, sizeof kMagic);
        for (const std::string& record : known_) append(file, record);
    }
    if (shipped_)                                           // after the file: what the pack has does not go into it
        shipped_([&](const std::string& line) {
            const std::string record = recordOfLine(line);
            if (!record.empty()) take(record);
        });
}

void PipelineAhead::prepare(Device& device, const void* vertex, size_t vertexSize, const void* pixel, size_t pixelSize)
{
    uint64_t v[2], p[2];
    shaderChecksum(vertex, vertexSize, v);
    shaderChecksum(pixel, pixelSize, p);
    if (!(v[0] | v[1]) || !(p[0] | p[1])) return;
    std::vector<std::string> records;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        load();
        const auto found = byPair_.find(pairOf(v, p));
        if (found == byPair_.end()) return;
        records = found->second;
    }
    const slowframe::Behind notInAFrame;
    ShaderRef vertexShader, pixelShader;
    for (const std::string& record : records) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!prepared_.emplace(record, Prepared()).second) continue;   // ready, being made, or already used on this level
            prepared_[record].maker = GetCurrentThreadId();
        }
        PipelineRef out;
        try {
            PipelineDesc desc;
            if (readRecord(record, desc)) {
                if (!vertexShader) vertexShader = device.createShader(Stage::Vertex, vertex, vertexSize);
                if (!pixelShader) pixelShader = device.createShader(Stage::Pixel, pixel, pixelSize);
                desc.vertex = vertexShader;
                desc.pixel = pixelShader;
                if (vertexShader && pixelShader) out = device.createPipeline(desc);
            }
        } catch (...) {}                                    // out of memory: the draw tries again and reports
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = prepared_.find(record);
        if (found != prepared_.end()) {
            if (found->second.raised) SetThreadPriority(GetCurrentThread(), found->second.priority);
            if (out) {
                found->second.pipeline = std::move(out);
                found->second.vertex = vertexShader;
                found->second.pixel = pixelShader;
                found->second.ready = true;
                found->second.maker = 0;
                ++counts_.ready;
            } else prepared_.erase(found);
        }
        done_.notify_all();
    }
}

PipelineRef PipelineAhead::take(const PipelineDesc& desc)
{
    const std::string record = recordOf(desc);
    if (record.empty()) return nullptr;
    std::unique_lock<std::mutex> lock(mutex_);
    auto found = prepared_.find(record);
    if (found == prepared_.end()) return nullptr;
    if (!found->second.ready) {
        ++counts_.waited;
        // the maker runs at the lowest priority, and now a frame waits for it
        if (const HANDLE maker = OpenThread(THREAD_SET_INFORMATION | THREAD_QUERY_INFORMATION, FALSE, found->second.maker)) {
            if (!found->second.raised) { found->second.raised = true; found->second.priority = GetThreadPriority(maker); }
            SetThreadPriority(maker, THREAD_PRIORITY_NORMAL);
            CloseHandle(maker);
        }
        const slowframe::Zone zone("waits for a pipeline that another thread makes");
        done_.wait(lock, [&] { found = prepared_.find(record); return found == prepared_.end() || found->second.ready; });
        if (found == prepared_.end()) return nullptr;
    }
    ++counts_.used;
    PipelineRef out = std::move(found->second.pipeline);
    // the entry stays without its objects, so no thread makes the same pipeline again; a second shader object of the same content makes its own
    if (!out) { --counts_.used; return nullptr; }
    found->second.pipeline.reset();
    found->second.vertex.reset();
    found->second.pixel.reset();
    return out;
}

void PipelineAhead::index(const std::string& record)
{
    byPair_[record.substr(0, kPairBytes)].push_back(record);
    vertexes_.insert(record.substr(0, 2 * sizeof(uint64_t)));
}

bool PipelineAhead::knowsVertex(const void* vertex, size_t vertexSize)
{
    uint64_t v[2];
    shaderChecksum(vertex, vertexSize, v);
    std::lock_guard<std::mutex> lock(mutex_);
    load();
    return vertexes_.count(std::string(reinterpret_cast<const char*>(v), sizeof v)) != 0;
}

void PipelineAhead::learn(const std::string& record)
{
    if (record.empty() || record.size() > kMostRecordBytes) return;
    load();
    if (known_.size() >= kMostRecords || !known_.insert(record).second) return;
    index(record);
    if (file_.empty()) return;
    std::ofstream file(file_, std::ios::binary | std::ios::app);
    append(file, record);
}

void PipelineAhead::learnBetter(const std::string& record)
{
    if (better_.empty() || record.size() <= kPairBytes) return;
    uint64_t sums[4];
    std::memcpy(sums, record.data(), sizeof sums);
    bool any = false;
    for (int i = 0; i < 4; i += 2) {
        const auto found = better_.find({ sums[i], sums[i + 1] });
        if (found == better_.end()) continue;
        sums[i] = found->second.first;
        sums[i + 1] = found->second.second;
        any = true;
    }
    if (!any) return;
    std::string out = record;
    std::memcpy(&out[0], sums, sizeof sums);
    learn(out);
}

void PipelineAhead::better(const uint64_t from[2], const uint64_t to[2])
{
    if (!(from[0] | from[1]) || !(to[0] | to[1]) || (from[0] == to[0] && from[1] == to[1])) return;
    std::lock_guard<std::mutex> lock(mutex_);
    load();
    better_[{ from[0], from[1] }] = { to[0], to[1] };
    std::vector<std::string> with;
    for (const std::string& record : known_)
        if (!std::memcmp(record.data(), from, 16) || !std::memcmp(record.data() + 16, from, 16)) with.push_back(record);
    for (const std::string& record : with) learnBetter(record);
}

void PipelineAhead::made(const PipelineDesc& desc, double milliseconds, bool inDraw)
{
    const std::string record = recordOf(desc);
    std::lock_guard<std::mutex> lock(mutex_);
    if (inDraw) {
        ++counts_.inDraw;
        counts_.inDrawMs += milliseconds;
        if (milliseconds > counts_.longestMs) counts_.longestMs = milliseconds;
        load();
        ++(record.empty() || record.size() > kMostRecordBytes ? why_.nameless : known_.count(record) ? why_.late : why_.fresh);
    }
    if (record.empty() || record.size() > kMostRecordBytes) return;
    prepared_[record].ready = true;                         // no thread needs to make it any more
    learn(record);
    learnBetter(record);
}

void PipelineAhead::reset()
{
    std::vector<Prepared> dropped;                          // released outside the lock
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = prepared_.begin(); it != prepared_.end();) {
        if (!it->second.ready) { ++it; continue; }          // a thread is making it
        if (it->second.pipeline && !it->second.kept) { it->second.kept = true; ++it; continue; }
        dropped.push_back(std::move(it->second));
        it = prepared_.erase(it);
    }
    counts_ = Counts();
}

PipelineAhead::Why PipelineAhead::takeWhy()
{
    std::lock_guard<std::mutex> lock(mutex_);
    const Why out = why_;
    why_ = Why();
    return out;
}

PipelineAhead::Counts PipelineAhead::counts() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    Counts out = counts_;
    out.known = static_cast<unsigned>(known_.size());
    return out;
}

} // namespace bf2rhi
