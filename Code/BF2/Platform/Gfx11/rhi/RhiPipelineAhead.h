// [CHOSEN, not recovered] DX12 renderer: pipelines made ready before their first draw (on; BF2_DX12_PIPEAHEAD=0 turns it off).
//
// On D3D12 the graphics driver compiles a pair of shaders when a pipeline is created, together with the blend, depth and
// target state. Without this file that happens inside the first draw and stops the frame. Here:
// - pipelines.bin in the shader store holds the description of every pipeline that was made on this computer, with the
//   checksums of its two shaders (DXBC containers carry one) in place of the shaders.
// - A thread that has the byte code of a pair ready (d9/LinkAhead.h) makes the pipelines that the file knows for it.
// - PipelineCache asks here before it makes one itself, and waits when a thread has started it.
// The first visit to a place still makes its pipelines in the draw (or behind the game: RhiDrawLater.h); the next start finds them ready.
// - The shader pack of a mod (fx/ShaderPack.h) can bring the descriptions too: pipelines.txt in it. Then the first start knows them already.
#pragma once
#include "Rhi.h"
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bf2rhi {

class PipelineAhead {
public:
    static bool wanted();                                   // not with BF2_DX12_PIPEAHEAD=0

    using Take = std::function<void(const std::string&)>;

    // `file` in the shader store; read at the first use. Empty: nothing is learned. `shipped` gives the lines of pipelines.txt in the pack; it is called once, at the first use.
    explicit PipelineAhead(std::string file, std::function<void(const Take&)> shipped = nullptr) : file_(std::move(file)), shipped_(std::move(shipped)) {}

    // Any thread: makes the known pipelines of this pair of DXBC shaders on the calling thread.
    void prepare(Device& device, const void* vertex, size_t vertexSize, const void* pixel, size_t pixelSize);
    // The ready pipeline for `desc`, or empty: the caller makes it and calls made(). Waits for a thread that has started it.
    PipelineRef take(const PipelineDesc& desc);
    void made(const PipelineDesc& desc, double milliseconds, bool inDraw);
    // The store has a better form of a shader now (fx/ShaderLater.h) and gives it from the next level load on: every pipeline known for the old one is known for the new one too.
    void better(const uint64_t from[2], const uint64_t to[2]);
    // Level change. What was made and not used stays for one more level: some effects live on, and their pairs are not given to prepare() again.
    void reset();
    // Any thread: true when a known pipeline has this vertex shader. LinkAhead does such pairs first.
    bool knowsVertex(const void* vertex, size_t vertexSize);

    struct Counts { unsigned known = 0, ready = 0, used = 0, waited = 0, inDraw = 0; double inDrawMs = 0, longestMs = 0; };
    // Since the last call of reset().
    Counts counts() const;
    // Why draws made pipelines themselves since the last call: `fresh` was never made on this computer, `late` is in the file but was not ready, `nameless` can not go into the file.
    struct Why { unsigned fresh = 0, late = 0, nameless = 0; };
    Why takeWhy();

private:
    struct Prepared {
        PipelineRef pipeline;
        ShaderRef vertex, pixel;                            // kept: the draw gets the same shader objects (Device::createShader)
        bool ready = false;
        bool raised = false;                                // a draw waits and gave its maker a higher priority
        bool kept = false;                                  // over one level change
        unsigned long maker = 0;
        int priority = 0;                                   // of the maker, before a draw raised it
    };
    void load();                                            // mutex_ held

    const std::string file_;
    const std::function<void(const Take&)> shipped_;
    mutable std::mutex mutex_;                              // guards all below
    std::condition_variable done_;
    bool read_ = false;
    std::unordered_map<std::string, std::vector<std::string>> byPair_;   // shader checksums -> records
    std::unordered_set<std::string> known_;                 // all records
    std::unordered_set<std::string> vertexes_;              // the checksums of their vertex shaders
    std::unordered_map<std::string, Prepared> prepared_;
    std::map<std::pair<uint64_t, uint64_t>, std::pair<uint64_t, uint64_t>> better_;    // checksum of a shader -> that of its better form, in this run
    void learn(const std::string& record);                  // mutex_ held: `record` goes into the file if it is new
    void learnBetter(const std::string& record);            // mutex_ held: the same with the better forms of its shaders
    void index(const std::string& record);                  // mutex_ held: a new record of known_
    Counts counts_;
    Why why_;
};

// A copy of the name that stays valid until the game ends: a description only points to its names. Any thread.
const char* semanticName(const std::string& name);

// The checksum that a DXBC container carries in its bytes 4 to 19; both words 0 when there is none.
void shaderChecksum(const void* bytecode, size_t size, uint64_t out[2]);

// For the one who writes a pack: every pipeline of a pipelines.bin as one line of text. A file that cannot be read gives none.
void pipelineLines(const std::string& file, const std::function<void(const std::string&)>& take);
// The two shaders of such a line, by their checksums. False: no line of this version.
bool pipelineLineShaders(const std::string& line, uint64_t vertex[2], uint64_t pixel[2]);

} // namespace bf2rhi
