#pragma once
#include <atomic>
#include <unordered_map>
#include <stdexcept>
#include "TerrainPresentation.h"

namespace world
{
// One producer at a time. Only the atomic diagnostic counters are read by the UI.
class EnvironmentSampleCache
{
    struct Key
    {
        std::int64_t x, z; bool presented;
        bool operator==(const Key& b) const { return x == b.x && z == b.z && presented == b.presented; }
    };
    struct Hash
    {
        std::size_t operator()(const Key& key) const
        { return static_cast<std::size_t>(Mix64(static_cast<std::uint64_t>(key.x))
            ^ Mix64(static_cast<std::uint64_t>(key.z)) ^ static_cast<std::uint64_t>(key.presented)); }
    };
    struct Entry { Key key; EnvironmentSample sample; Entry* previous = nullptr; Entry* next = nullptr; };
    void Unlink(Entry* entry)
    {
        if (entry->previous) entry->previous->next = entry->next; else head_ = entry->next;
        if (entry->next) entry->next->previous = entry->previous; else tail_ = entry->previous;
    }
    void LinkFront(Entry* entry)
    {
        entry->previous = nullptr; entry->next = head_;
        if (head_) head_->previous = entry; else tail_ = entry;
        head_ = entry;
    }
public:
    explicit EnvironmentSampleCache(std::uint64_t seed, std::size_t capacity = 262144)
        : generator_(seed), capacity_(capacity) { if (!capacity) throw std::invalid_argument("Cache capacity must be positive"); }
    EnvironmentSample Get(WorldPosition position, bool presented)
    {
        if (presented) position = TerraceCellCenter(position);
        const Key key{ position.x, position.z, presented };
        const auto found = samples_.find(key);
        if (found != samples_.end())
        {
            ++hits_;
            auto* entry = &found->second;
            if (entry != head_) { Unlink(entry); LinkFront(entry); }
            return found->second.sample;
        }
        ++misses_;
        const auto sample = presented ? PresentedGroundSample(generator_, position) : generator_.Sample(position);
        if (samples_.size() >= capacity_)
        {
            const auto victim = tail_->key; Unlink(tail_); samples_.erase(victim);
        }
        auto inserted = samples_.emplace(key, Entry{ key, sample });
        // unordered_map rehash preserves references/pointers to its elements.
        LinkFront(&inserted.first->second);
        return sample;
    }
    std::uint64_t Hits() const { return hits_.load(); }
    std::uint64_t Misses() const { return misses_.load(); }
private:
    EnvironmentGenerator generator_;
    std::size_t capacity_;
    std::unordered_map<Key, Entry, Hash> samples_;
    Entry* head_ = nullptr;
    Entry* tail_ = nullptr;
    std::atomic<std::uint64_t> hits_{0}, misses_{0};
};
}
