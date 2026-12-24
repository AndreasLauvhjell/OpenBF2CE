// [CHOSEN, not recovered] DX12 renderer: a small map from a pointer to a value for data that lives as long as one command list. No graphics API here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace bf2rhi {

// Open addressing over a dense list of entries, in insertion order. The interface is the part of std::map that the D3D12 backend uses. clear() keeps the memory and costs the same for any
// size: a slot belongs to the map only while its generation is the current one. Pointers and iterators into the map are valid until the next insertion.
template<class Key, class Value>
class FlatStates {
public:
    using Entry = std::pair<Key*, Value>;
    using iterator = Entry*;

    iterator begin() { return entries_.data(); }
    iterator end() { return entries_.data() + entries_.size(); }
    size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }

    void clear()
    {
        entries_.clear();
        if (++generation_ == 0) {   // the counter went round: the old marks would look current again
            for (Slot& s : slots_) s.generation = 0;
            generation_ = 1;
        }
    }
    iterator find(const Key* key)
    {
        if (entries_.empty()) return end();
        for (size_t at = hash(key) & (slots_.size() - 1);; at = (at + 1) & (slots_.size() - 1)) {
            const Slot& s = slots_[at];
            if (s.generation != generation_) return end();
            if (entries_[s.entry].first == key) return entries_.data() + s.entry;
        }
    }
    // The entry of `key`, made with `value` when there is none. second: true when it was made.
    std::pair<iterator, bool> emplace(Key* key, Value value)
    {
        if ((entries_.size() + 1) * 2 > slots_.size()) grow();
        size_t at = hash(key) & (slots_.size() - 1);
        for (;; at = (at + 1) & (slots_.size() - 1)) {
            const Slot& s = slots_[at];
            if (s.generation != generation_) break;
            if (entries_[s.entry].first == key) return { entries_.data() + s.entry, false };
        }
        slots_[at] = { generation_, static_cast<uint32_t>(entries_.size()) };
        entries_.emplace_back(key, value);
        return { entries_.data() + entries_.size() - 1, true };
    }
    Value& operator[](Key* key) { return emplace(key, Value()).first->second; }

private:
    struct Slot { uint32_t generation, entry; };
    static size_t hash(const Key* key)
    {
        const uint64_t bits = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(key)) * 0x9E3779B97F4A7C15ull;
        return static_cast<size_t>(bits >> 32);
    }
    void grow()
    {
        slots_.assign(slots_.empty() ? 256 : slots_.size() * 2, Slot{ 0, 0 });
        for (size_t i = 0; i < entries_.size(); ++i) {
            size_t at = hash(entries_[i].first) & (slots_.size() - 1);
            while (slots_[at].generation == generation_) at = (at + 1) & (slots_.size() - 1);
            slots_[at] = { generation_, static_cast<uint32_t>(i) };
        }
    }
    std::vector<Entry> entries_;
    std::vector<Slot> slots_;
    uint32_t generation_ = 1;
};

} // namespace bf2rhi
