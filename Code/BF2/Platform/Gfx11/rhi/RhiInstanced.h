// [CHOSEN, not recovered] DX12 renderer: equal things as one draw (BF2_DX_INSTANCE, off by default). No graphics API here.
//
// In a draw run (BF2_DX_DRAWRUN) equal things stand one after the other: same mesh, same textures, same pixel constants, only the vertex constants are new. With BF2_DX_CBDIRECT these constant
// blocks stand one behind the other in memory that the card reads, all with the same distance. So nothing has to be copied: the slot gets the address of the first block, and the vertex shader
// adds "number of the instance x size of a block" to each constant that it reads. The backend draws the instances in order, so the picture is that of the single draws.
//
// The changed vertex shader is made from the finished byte code (withInstances), not from the effect text: each read cb0[n] becomes cb0[n + r.x], and r.x is set in the first line. It works for
// every kind of constant. Where the shader uses an index of its own (bones), r.x is added to that index in front of the command.
// The second pipeline is made on a thread of low priority when a group first asks for it. Until it is ready the draws stay single, so nothing waits for it.
#pragma once
#include "RhiDepthFirst.h"
#include "RhiEarlyDepth.h"
#include <chrono>

namespace bf2rhi {

// 0: off. Else the smallest group that is joined (BF2_DX_INSTANCE=1 means 4: a smaller group saves less than the change of the pipeline costs).
inline uint32_t instanceGroup()
{
    static const uint32_t least = [] { const char* const e = std::getenv("BF2_DX_INSTANCE"); const int n = e ? std::atoi(e) : 0; return n <= 0 ? 0u : n == 1 ? 4u : static_cast<uint32_t>(n); }();
    return least;
}

enum : uint32_t { MaxInstanceRows = 4096 };      // rows of 16 bytes that one constant slot can show

namespace dxbc {

enum : uint32_t { CustomData = 53, Iadd = 30, Imul = 38, DclConstantBuffer = 89, DclInput = 95, DclInputSgv = 96, DclTemps = 104 };
enum : uint32_t { Indexed = 1u << 11 };              // of DclConstantBuffer: the shader reads it with a register
enum : uint32_t { TypeImmediate32 = 4, TypeImmediate64 = 5, TypeConstantBuffer = 8 };

inline bool isDeclaration(uint32_t opcode) { return (opcode >= 88 && opcode <= 106) || (opcode >= 143 && opcode <= 162); }

// What a command needs in front of it: sums of an index of the shader and r<temp>.x, in the other three parts of r<temp>.
struct IndexSums { std::vector<uint32_t> words; uint32_t used = 0; };

// Reads one operand of an instruction and writes it to `out`; a read of constant slot 0 gets "+ r<temp>.x". `at` moves behind the operand. False: something this code does not know.
inline bool copyOperand(const uint32_t* words, size_t& at, size_t end, uint32_t temp, bool nested, std::vector<uint32_t>& out, unsigned& changed, IndexSums& sums)
{
    if (at >= end) return false;
    const size_t head = out.size();
    uint32_t token = words[at++];
    out.push_back(token);
    for (uint32_t more = token; more >> 31;) {
        if (at >= end) return false;
        more = words[at++];
        out.push_back(more);
    }
    const uint32_t type = (token >> 12) & 0xFF, dimensions = (token >> 20) & 3;
    if (type == TypeImmediate32 || type == TypeImmediate64) {
        const uint32_t components = token & 3, count = (components == 2 ? 4u : components == 1 ? 1u : 0u) * (type == TypeImmediate64 ? 2u : 1u);
        if (at + count > end) return false;
        out.insert(out.end(), words + at, words + at + count);
        at += count;
        return true;
    }
    bool slot0 = false;
    for (uint32_t i = 0; i < dimensions; ++i) {
        const uint32_t kind = (token >> (22 + 3 * i)) & 7;
        if (kind != 0 && kind != 2 && kind != 3) return false;
        if (type == TypeConstantBuffer && i == 0) {
            if (kind != 0 || dimensions != 2 || at >= end) return false;
            slot0 = words[at] == 0;
        }
        if (slot0 && i == 1) {
            if (nested || at >= end) return false;
            out.push_back(kind == 2 ? 0u : words[at++]);
            out[head] = (token & ~(7u << 25)) | (3u << 25);                // a number and a register
            uint32_t part = 0;                                             // r<temp>.x
            if (kind != 0) {
                std::vector<uint32_t> index;
                if (!copyOperand(words, at, end, temp, true, index, changed, sums) || sums.used == 3) return false;
                part = ++sums.used;
                const uint32_t add[3] = { Iadd | static_cast<uint32_t>(5 + index.size()) << 24, 0x00100002u | (16u << part), temp };   // r<temp>.<part> = index + r<temp>.x
                const uint32_t start[2] = { 0x0010000Au, temp };
                sums.words.insert(sums.words.end(), add, add + 3);
                sums.words.insert(sums.words.end(), index.begin(), index.end());
                sums.words.insert(sums.words.end(), start, start + 2);
            }
            out.push_back(0x0010000Au | part << 4);
            out.push_back(temp);
            ++changed;
            continue;
        }
        if (kind == 0 || kind == 3) {
            if (at >= end) return false;
            out.push_back(words[at++]);
        }
        if ((kind == 2 || kind == 3) && !copyOperand(words, at, end, temp, true, out, changed, sums)) return false;
    }
    return true;
}

} // namespace dxbc

// The same vertex shader, whose instance n reads its constants (slot 0) n * rows further on. Empty when the byte code has something that this function does not know; `why` says what.
inline std::vector<uint8_t> withInstances(const void* bytecode, size_t size, uint32_t rows, const char*& why)
{
    using namespace dxbc;
    std::vector<uint8_t> none;
    const uint8_t* const bytes = static_cast<const uint8_t*>(bytecode);
    const auto word = [bytes](size_t at) { uint32_t v; std::memcpy(&v, bytes + at, sizeof v); return v; };
    why = "not a container";
    if (size < 36 || (size & 3) || std::memcmp(bytes, "DXBC", 4) != 0 || word(24) != size) return none;
    uint32_t sum[4];
    dxbcChecksum(bytes, size, sum);
    if (std::memcmp(sum, bytes + 4, sizeof sum) != 0) return none;
    const uint32_t chunks = word(28);
    if (chunks > 32 || 32 + size_t(chunks) * 4 > size) return none;
    std::vector<std::vector<uint8_t>> parts(chunks);                       // the chunks, with their heads
    size_t signature = chunks, program = chunks;
    for (uint32_t i = 0; i < chunks; ++i) {
        const size_t at = word(32 + size_t(i) * 4);
        if (at + 8 > size || at + 8 + size_t(word(at + 4)) > size) return none;
        parts[i].assign(bytes + at, bytes + at + 8 + word(at + 4));
        if (!std::memcmp(bytes + at, "ISGN", 4)) signature = i;
        if (!std::memcmp(bytes + at, "SHEX", 4) || !std::memcmp(bytes + at, "SHDR", 4)) program = i;
    }
    why = "no input list or program";
    if (signature == chunks || program == chunks) return none;

    // The list of inputs gets SV_InstanceID in the first free register.
    uint32_t input = 0;
    {
        std::vector<uint8_t>& p = parts[signature];
        const auto get = [&p](size_t at) { uint32_t v; std::memcpy(&v, &p[at], sizeof v); return v; };
        if (p.size() < 16) return none;
        const uint32_t count = get(8);
        if (count > 32 || get(12) != 8 || 16 + size_t(count) * 24 > p.size()) return none;
        for (uint32_t i = 0; i < count; ++i) {
            const size_t at = 16 + size_t(i) * 24;
            why = "reads the number of the instance already";
            if (get(at + 8) == 8) return none;
            why = "input list";
            if (get(at) + size_t(8) >= p.size()) return none;
            if (get(at + 16) != 0xFFFFFFFFu) input = std::max(input, get(at + 16) + 1);
        }
        why = "no free input";
        if (input >= 32) return none;
        std::vector<uint8_t> to(p.begin(), p.begin() + 16 + count * 24);
        const uint32_t added = 24;
        for (uint32_t i = 0; i < count; ++i) { const uint32_t name = get(16 + size_t(i) * 24) + added; std::memcpy(&to[16 + size_t(i) * 24], &name, 4); }
        static const char kName[16] = "SV_InstanceID";
        const uint32_t names = static_cast<uint32_t>(p.size() - 16 - count * 24);
        const uint32_t element[6] = { 8 + (count + 1) * 24 + names, 0, 8 /* instance id */, 1 /* uint */, input, 0x00000101u /* x, read */ };
        to.insert(to.end(), reinterpret_cast<const uint8_t*>(element), reinterpret_cast<const uint8_t*>(element) + sizeof element);
        to.insert(to.end(), p.begin() + 16 + count * 24, p.end());
        to.insert(to.end(), kName, kName + sizeof kName);
        const uint32_t counts[2] = { static_cast<uint32_t>(to.size()) - 8, count + 1 };
        std::memcpy(&to[4], counts, sizeof counts);
        p.swap(to);
    }

    // The program.
    {
        std::vector<uint8_t>& p = parts[program];
        std::vector<uint32_t> from((p.size() - 8) / 4), to, command;
        why = "shader model";
        if (from.size() < 2) return none;
        std::memcpy(from.data(), &p[8], from.size() * 4);
        if (from[0] != 0x00010050u && from[0] != 0x00010040u && from[0] != 0x00010041u) return none;     // vs_5_0, vs_4_0, vs_4_1
        why = "length of the program";
        if (from[1] > from.size() || from[1] < 2) return none;
        to.reserve(from.size() + 256);
        to.push_back(from[0]);
        to.push_back(0);
        uint32_t temp = 0;                                                 // the new register: the first behind those of the shader
        unsigned changed = 0;
        bool temps = false, buffer = false, declared = false, started = false;
        const auto declareInput = [&to, &declared, input] {
            if (declared) return;
            declared = true;
            const uint32_t words[4] = { DclInputSgv | (4u << 24), 0x00101012u, input, 8u };      // dcl_input_sgv v<input>.x, instance_id
            to.insert(to.end(), words, words + 4);
        };
        for (size_t at = 2; at < from[1];) {
            const uint32_t token = from[at], opcode = token & 0x7FF;
            const size_t length = opcode == CustomData ? (at + 1 < from[1] ? from[at + 1] : 0) : (token >> 24) & 0x7F;
            why = "length of a command";
            if (!length || at + length > from[1]) return none;
            const size_t end = at + length;
            if (opcode == CustomData) {
                to.insert(to.end(), from.begin() + at, from.begin() + end);
            } else if (isDeclaration(opcode)) {
                if (opcode == DclInput) declareInput();                    // in front of the other inputs
                const size_t own = to.size();
                to.insert(to.end(), from.begin() + at, from.begin() + end);
                if (opcode == DclTemps) {
                    why = "registers";
                    temp = to[own + 1]++;
                    if (temp + 1 > 4096) return none;
                    temps = true;
                } else if (opcode == DclConstantBuffer) {
                    why = "constants of a kind that is not known";
                    if (length != 4) return none;
                    if (to[own + 2] == 0) {
                        to[own] |= Indexed;
                        to[own + 3] = MaxInstanceRows;
                        buffer = true;
                    }
                }
            } else {
                why = "no constants";
                if (!buffer) return none;
                if (!started) {
                    started = true;
                    declareInput();
                    if (!temps) { to.push_back(DclTemps | (2u << 24)); to.push_back(1); }
                    const uint32_t first[8] = { Imul | (8u << 24), 0x0000D000u /* no upper half */, 0x00100012u, temp, 0x0010100Au, input, 0x00004001u, rows };   // r<temp>.x = v<input>.x * rows
                    to.insert(to.end(), first, first + 8);
                }
                IndexSums sums;
                command.clear();
                size_t read = at;
                command.push_back(from[read++]);
                why = "an operand";
                for (uint32_t more = token; more >> 31;) { if (read >= end) return none; more = from[read++]; command.push_back(more); }
                while (read < end) if (!copyOperand(from.data(), read, end, temp, false, command, changed, sums)) return none;
                if (command.size() > 127) return none;
                command[0] = (command[0] & ~(0x7Fu << 24)) | static_cast<uint32_t>(command.size()) << 24;
                to.insert(to.end(), sums.words.begin(), sums.words.end());
                to.insert(to.end(), command.begin(), command.end());
            }
            at = end;
        }
        why = "no constants";
        if (!changed) return none;
        to[1] = static_cast<uint32_t>(to.size());
        const uint32_t length = static_cast<uint32_t>(to.size() * 4);
        p.resize(8 + length);
        std::memcpy(&p[4], &length, 4);
        std::memcpy(&p[8], to.data(), length);
    }

    // The container again.
    std::vector<uint8_t> out(bytes, bytes + 32 + size_t(chunks) * 4);
    for (uint32_t i = 0; i < chunks; ++i) {
        const uint32_t at = static_cast<uint32_t>(out.size());
        std::memcpy(&out[32 + size_t(i) * 4], &at, 4);
        out.insert(out.end(), parts[i].begin(), parts[i].end());
    }
    const uint32_t whole = static_cast<uint32_t>(out.size());
    std::memcpy(&out[24], &whole, 4);
    dxbcChecksum(out.data(), out.size(), sum);
    std::memcpy(&out[4], sum, sizeof sum);
    why = "";
    return out;
}

struct InstanceCounts {
    std::atomic<unsigned> ready{ 0 }, failed{ 0 };                                                  // pipelines
    std::atomic<unsigned long long> records{ 0 }, groups{ 0 }, joined{ 0 };                         // records of the runs; the groups that went out as one draw and the draws in them
    std::atomic<unsigned long long> waits{ 0 }, refused{ 0 };                                       // draws in groups whose pipeline was not ready, or cannot be made
    std::atomic<unsigned long long> mesh{ 0 }, textures{ 0 }, pixels{ 0 }, place{ 0 };              // why a record did not go on the group before it: another mesh, textures, pixel constants, or memory elsewhere
};
inline InstanceCounts& instanceCounts() { static InstanceCounts& c = *new InstanceCounts; return c; }

// Makes the pipelines for groups. One per PipelineCache; the device must live longer.
class InstanceMaker {
public:
    explicit InstanceMaker(EarlyDepthMaker& early) : early_(early) {}
    ~InstanceMaker() { stop(); }

    // Keeps what is needed to make the second pipeline later. Only when the switch is on.
    static void remember(const PipelineDesc& desc, Pipeline& pipeline)
    {
        if (!instanceGroup() || pipeline.source || !desc.vertex || !desc.pixel) return;
        auto source = std::make_shared<PipelineSource>();
        source->desc = desc;
        source->vertex = desc.vertex;          // weak: a pipeline does not keep the shaders of an old map
        source->pixel = desc.pixel;
        source->desc.vertex.reset();
        source->desc.pixel.reset();
        pipeline.source = std::move(source);
    }

    // Any translating thread. The pipeline whose instance n reads its vertex constants n * rows further on; null when it is not ready (it is asked for then) or cannot be made.
    const PipelineRef* twin(Device& device, const PipelineRef& pipeline, uint32_t rows)
    {
        const int state = pipeline->instancedState.load(std::memory_order_acquire);
        if (state == Pipeline::Ready) return pipeline->instancedRows == rows ? &pipeline->instanced : nullptr;
        if (state != Pipeline::NotAsked || !pipeline->source) return nullptr;
        int before = Pipeline::NotAsked;
        if (!pipeline->instancedState.compare_exchange_strong(before, Pipeline::Asked)) return nullptr;
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_) return nullptr;
        waiting_.push_back({ &device, pipeline, rows });
        if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
        signal_.notify_one();
        return nullptr;
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
            waiting_.clear();
        }
        signal_.notify_one();
        if (!thread_.joinable()) return;
        thread_.join();
        tell();
    }

private:
    struct Work { Device* device; std::weak_ptr<Pipeline> pipeline; uint32_t rows; };

    void run()
    {
#if defined(_WIN32)
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
        auto next = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        for (;;) {
            Work work;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                while (!stop_ && waiting_.empty())
                    if (signal_.wait_until(lock, next) == std::cv_status::timeout) { lock.unlock(); tell(); lock.lock(); next = std::chrono::steady_clock::now() + std::chrono::seconds(20); }
                if (stop_) return;
                work = std::move(waiting_.front());
                waiting_.pop_front();
            }
            const PipelineRef normal = work.pipeline.lock();
            if (!normal) continue;
            PipelineRef made;
            try { made = make(work, *normal); } catch (...) {}
            InstanceCounts& counts = instanceCounts();
            if (made) {
                normal->instanced = made;
                normal->instancedRows = work.rows;
                counts.ready.fetch_add(1);
            } else counts.failed.fetch_add(1);
            normal->instancedState.store(made ? Pipeline::Ready : Pipeline::Never, std::memory_order_release);
        }
    }

    PipelineRef make(const Work& work, const Pipeline& normal)
    {
        const ShaderRef vertex = normal.source->vertex.lock(), pixel = normal.source->pixel.lock();
        if (!vertex || !pixel) return nullptr;
        if (!vertex->instanced && !vertex->instancedRows) {               // once per shader; only this thread touches the two
            vertex->instancedRows = work.rows;
            const char* why = "the byte code is not kept";
            const std::vector<uint8_t>* const code = vertex->byteCode();
            const std::vector<uint8_t> changed = code ? withInstances(code->data(), code->size(), work.rows, why) : std::vector<uint8_t>();
            if (!changed.empty()) { vertex->instanced = work.device->createShader(Stage::Vertex, changed.data(), changed.size()); why = "the device refused it"; }
            if (!vertex->instanced && told_++ < 8) std::fprintf(stderr, "bf2rhi: BF2_DX_INSTANCE: no shader for groups: %s\n", why);
        }
        if (!vertex->instanced || vertex->instancedRows != work.rows) return nullptr;
        PipelineDesc desc = normal.source->desc;
        desc.vertex = vertex->instanced;
        desc.pixel = pixel;
        PipelineRef made = work.device->createPipeline(desc);
        if (made) {
            addDepthTwin(*work.device, desc, *made);
            early_.add(*work.device, desc, made);
        }
        return made;
    }

    static void tell()
    {
        const InstanceCounts& c = instanceCounts();
        const unsigned long long groups = c.groups.load(), joined = c.joined.load();
        std::fprintf(stderr, "bf2rhi: BF2_DX_INSTANCE: %llu draws in runs, %llu of them went out as %llu draws; %llu waited for a pipeline, %llu cannot; %u pipelines ready, %u failed. A new group began because of the mesh %llu, "
                     "textures %llu, pixel constants %llu, place in memory %llu\n", c.records.load(), joined, groups, c.waits.load(), c.refused.load(), c.ready.load(), c.failed.load(), c.mesh.load(),
                     c.textures.load(), c.pixels.load(), c.place.load());
    }

    EarlyDepthMaker& early_;           // BF2_DX_EARLYDEPTH for these pipelines too
    std::mutex mutex_;                 // guards the three below
    std::condition_variable signal_;
    std::deque<Work> waiting_;
    bool stop_ = false;
    std::thread thread_;
    unsigned told_ = 0;                // the thread only
};

} // namespace bf2rhi
