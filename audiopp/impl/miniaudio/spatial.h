#pragma once

#include "../../types.h"

#include <cstdint>

namespace audio
{
namespace detail
{
namespace miniaudio
{

/// The most output channels a device mixes.
constexpr std::uint32_t max_output_channels = 8;

/// The speed of sound Doppler shifts are worked out with, in units per second.
constexpr float speed_of_sound = 343.3f;

inline auto dot(const float3& a, const float3& b) -> float
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline auto subtract(const float3& a, const float3& b) -> float3
{
    return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}};
}

auto cross(const float3& a, const float3& b) -> float3;
auto normalized(const float3& value, const float3& fallback) -> float3;

/**
 * @brief The gain distance gives: full up to min, falling in a straight line to reach
 * 1 - rolloff at max and going on past it until it reaches 0, as OpenAL's linear model.
 */
auto compute_distance_gain(float distance, float min_distance, float max_distance, float rolloff) -> float;

/**
 * @brief Each output channel's gain for a mono sound coming from a direction in the listener's
 * frame: x to the right, y up, z behind. It gives the levels OpenAL Soft gives on the same outputs.
 *
 * @param direction The unit direction, or all zero for a sound on top of the listener.
 * @param channels The output channels, up to max_output_channels.
 * @param gains Receives one gain per channel.
 */
void compute_pan_gains(const float3& direction, std::uint32_t channels, float* gains);

/**
 * @brief The factor Doppler shift multiplies the pitch by, as OpenAL's model.
 *
 * @param to_source From the listener to the source.
 * @param listener_velocity The listener's velocity.
 * @param source_velocity The source's velocity.
 */
auto compute_doppler(const float3& to_source, const float3& listener_velocity, const float3& source_velocity) -> float;

} // namespace miniaudio
} // namespace detail
} // namespace audio
