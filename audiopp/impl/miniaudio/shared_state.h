#pragma once

#include "../../types.h"

#include <atomic>
#include <cfloat>
#include <cstdint>
#include <thread>

namespace audio
{
namespace detail
{
namespace miniaudio
{

/// Three floats the main thread writes and the audio thread reads. A read between two writes can
/// mix them, which is harmless for values that move a little each frame and are smoothed anyway.
class atomic_float3
{
public:
    atomic_float3() = default;
    explicit atomic_float3(const float3& value)
    {
        store(value);
    }

    void store(const float3& value)
    {
        for(std::size_t i = 0; i < value.size(); ++i)
        {
            values_[i].store(value[i], std::memory_order_relaxed);
        }
    }

    auto load() const -> float3
    {
        return {{values_[0].load(std::memory_order_relaxed),
                 values_[1].load(std::memory_order_relaxed),
                 values_[2].load(std::memory_order_relaxed)}};
    }

private:
    std::atomic<float> values_[3]{{0.0f}, {0.0f}, {0.0f}};
};

/// A filter or a send the main thread sets and the audio thread reads.
struct atomic_filter
{
    std::atomic<float> gain{1.0f};
    std::atomic<float> gain_low{1.0f};
    std::atomic<float> gain_high{1.0f};
};

/// A larger value the main thread sets and the audio thread picks up: the audio thread never waits,
/// and tries again next block when the main thread is writing.
template <typename T>
class shared_value
{
public:
    void store(const T& value)
    {
        while(lock_.test_and_set(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        value_ = value;
        version_.fetch_add(1, std::memory_order_relaxed);
        lock_.clear(std::memory_order_release);
    }

    /// Copies a value newer than the last one this returned true for.
    auto try_load(T& value) -> bool
    {
        if(version_.load(std::memory_order_relaxed) == loaded_version_ || lock_.test_and_set(std::memory_order_acquire))
        {
            return false;
        }
        value = value_;
        loaded_version_ = version_.load(std::memory_order_relaxed);
        lock_.clear(std::memory_order_release);
        return true;
    }

private:
    std::atomic_flag lock_ = ATOMIC_FLAG_INIT;
    std::atomic<std::uint32_t> version_{0};
    /// Audio thread only.
    std::uint32_t loaded_version_{0};
    T value_{};
};

/// The listener, which every voice reads on the audio thread. The axes give a sound's direction in the
/// listener's frame: x to the right, y up, z behind.
struct shared_listener
{
    atomic_float3 position{};
    atomic_float3 velocity{};
    atomic_float3 right{float3{{1.0f, 0.0f, 0.0f}}};
    atomic_float3 up{float3{{0.0f, 1.0f, 0.0f}}};
    atomic_float3 back{float3{{0.0f, 0.0f, -1.0f}}};
};

/// What a source tells its voice. It outlives every voice of the source, and a new voice starts from it.
struct shared_source
{
    std::atomic<float> volume{1.0f};
    std::atomic<float> pitch{1.0f};
    std::atomic<float> rolloff{1.0f};
    std::atomic<float> min_distance{1.0f};
    std::atomic<float> max_distance{FLT_MAX};
    std::atomic<bool> is_relative{false};
    atomic_float3 position{};
    atomic_float3 velocity{};
    atomic_filter direct_filter{};
};

} // namespace miniaudio
} // namespace detail
} // namespace audio
