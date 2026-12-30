// [CHOSEN, not recovered] DX12 renderer: steady shaders. Many constants of a large pixel shader never change while a level is played: which effects are on, how strong they are, the colour of sun and
// sky, where the light files lie. A pipeline of shader model 6 gets one more state whose pixel shader has these values written into it. The compiler then leaves out the parts that are off, joins
// sums and needs fewer registers, so the card works on more pixels at the same time. The vertex shader is the same one, so the depth is the same and the two states may be mixed in one picture.
//
// Nothing is guessed. SteadyWatch looks at the constants of a pipeline now and then. What stayed the same for a while is asked for, and the state is made on the threads of RhiSixTwin.h. EVERY draw
// compares its constants with the values that were written in. One bit of difference, and the draw takes the normal state: a changed setting counts at once, and a new state follows some seconds later.
//
// No graphics API here.
#pragma once
#include "RhiSteadySwitch.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace bf2rhi {

// A stretch of constant block b0 of a pixel shader whose values may be written into it. Bytes, multiples of 4.
struct SteadyPart { uint32_t offset = 0, size = 0; };
// A float of the block: where it stands and its bits.
struct SteadyValue { uint32_t offset = 0, bits = 0; };

// Grows with each new wish of a SteadyWatch, so that nobody has to look at all of them.
inline std::atomic<unsigned>& steadyAsked() { static std::atomic<unsigned> n{ 0 }; return n; }

// One for each pipeline with such constants.
class SteadyWatch {
public:
    enum : int { MostStates = 32 };      // for the life of the pipeline: levels (a server plays many without a new start), settings, screen sizes
    explicit SteadyWatch(const std::vector<SteadyPart>& parts)
    {
        for (const SteadyPart& p : parts)
            for (uint32_t at = p.offset; at + 4 <= p.offset + p.size; at += 4) places_.push_back(at);
        std::sort(places_.begin(), places_.end());
        places_.erase(std::unique(places_.begin(), places_.end()), places_.end());
        last_.resize(places_.size());
        since_.resize(places_.size());
        end_ = places_.empty() ? 0 : places_.back() + 4;
    }
    virtual ~SteadyWatch() = default;

    // A thread that records: the number of the state that a draw with these constants may use, -1 = none.
    int pick(const uint8_t* data, uint32_t size, uint64_t frame)
    {
        if (!data || size < end_) return -1;
        const int count = count_.load(std::memory_order_acquire), first = hint_.load(std::memory_order_relaxed);
        int found = -1;
        for (int i = 0; i < count && found < 0; ++i) {
            const int n = (first + i) % count;
            if (fits(states_[n], data)) found = n;
        }
        if (found >= 0 && found != first) hint_.store(found, std::memory_order_relaxed);
        if (found < 0 && frame >= next_.load(std::memory_order_relaxed)) look(data, frame);
        return found;
    }

    // The maker's threads. True: `out` is to be made; accept() or refuse() must follow.
    bool take(std::vector<SteadyValue>& out)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (step_ != Asked) return false;
        step_ = Making;
        out = wish_;
        return true;
    }
    // The state with the number count() is there. Only the maker adds states, one at a time for each pipeline.
    int count() const { return count_.load(std::memory_order_acquire); }
    void accept()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const int n = count_.load(std::memory_order_relaxed);
        State& s = states_[n];
        for (const SteadyValue& v : wish_) {
            if (s.runs.empty() || s.runs.back().offset + s.runs.back().size != v.offset) s.runs.push_back({ v.offset, 0 });
            s.runs.back().size += 4;
            const uint8_t* const b = reinterpret_cast<const uint8_t*>(&v.bits);
            s.bytes.insert(s.bytes.end(), b, b + 4);
        }
        hint_.store(n, std::memory_order_relaxed);
        count_.store(n + 1, std::memory_order_release);
        step_ = n + 1 < MostStates ? Looking : Done;
        samples_ = 0;
    }
    void refuse()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        step_ = Done;
    }

private:
    // 10 looks, 20 frames apart, with the same value: about a second at 200 frames a second, more on a slow card.
    enum : unsigned { Gap = 20, Looks = 10 };
    enum Step : uint8_t { Looking, Asked, Making, Done };
    struct State {
        std::vector<SteadyPart> runs;    // neighbours joined
        std::vector<uint8_t> bytes;      // the values, one after the other
    };

    static bool fits(const State& s, const uint8_t* data)
    {
        const uint8_t* want = s.bytes.data();
        for (const SteadyPart& r : s.runs) {
            if (std::memcmp(data + r.offset, want, r.size)) return false;
            want += r.size;
        }
        return true;
    }

    void look(const uint8_t* data, uint64_t frame)
    {
        std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
        if (!lock || frame < next_.load(std::memory_order_relaxed)) return;
        next_.store(frame + Gap, std::memory_order_relaxed);
        if (step_ != Looking) return;
        ++samples_;
        for (size_t i = 0; i < places_.size(); ++i) {
            uint32_t now;
            std::memcpy(&now, data + places_[i], 4);
            if (samples_ > 1 && now == last_[i]) continue;
            last_[i] = now;
            since_[i] = samples_;
        }
        if (samples_ < Looks) return;
        wish_.clear();
        for (size_t i = 0; i < places_.size(); ++i)
            if (samples_ - since_[i] + 1 >= Looks) wish_.push_back({ places_[i], last_[i] });
        if (wish_.empty()) return;
        step_ = Asked;
        steadyAsked().fetch_add(1, std::memory_order_release);
    }

    std::vector<uint32_t> places_;       // offsets that may be written in
    uint32_t end_ = 0;
    std::atomic<uint64_t> next_{ 0 };
    std::atomic<int> count_{ 0 }, hint_{ 0 };
    State states_[MostStates];           // the first count_ of them never change
    std::mutex mutex_;                   // guards all below
    Step step_ = Looking;
    unsigned samples_ = 0;
    std::vector<uint32_t> last_;
    std::vector<unsigned> since_;
    std::vector<SteadyValue> wish_;
};

} // namespace bf2rhi
