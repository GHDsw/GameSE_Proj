#pragma once
#include <atomic>
#include <list>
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
    struct Entry { EnvironmentSample sample; std::list<Key>::iterator recent; };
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
            ++hits_; recent_.splice(recent_.begin(), recent_, found->second.recent);
            return found->second.sample;
        }
        ++misses_;
        const auto sample = presented ? PresentedGroundSample(generator_, position) : generator_.Sample(position);
        if (samples_.size() >= capacity_) { samples_.erase(recent_.back()); recent_.pop_back(); }
        recent_.push_front(key); samples_.emplace(key, Entry{ sample, recent_.begin() });
        return sample;
    }
    std::uint64_t Hits() const { return hits_.load(); }
    std::uint64_t Misses() const { return misses_.load(); }
private:
    EnvironmentGenerator generator_;
    std::size_t capacity_;
    std::list<Key> recent_;
    std::unordered_map<Key, Entry, Hash> samples_;
    std::atomic<std::uint64_t> hits_{0}, misses_{0};
};
}
