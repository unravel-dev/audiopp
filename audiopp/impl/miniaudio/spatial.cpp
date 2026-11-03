#include "spatial.h"

#include <algorithm>
#include <cmath>

namespace audio
{
namespace detail
{
namespace miniaudio
{

namespace
{
constexpr float half_pi = 1.57079632679f;

/// A stereo output's law, measured from OpenAL Soft: the sound's left-right position moves half the
/// level between the channels, and a sound in front gains this much on one behind.
constexpr float stereo_side_gain = 0.5f;
constexpr float stereo_front_gain = 0.0957f;

/// Sounds in front pan this much wider than they sit, reaching the side at 60 degrees.
constexpr float front_azimuth_scale = 1.5f;

/// A sound outrunning its own waves has no real pitch: these bound what the resampler is asked for.
constexpr float min_doppler = 0.01f;
constexpr float max_doppler = 16.0f;

/// Below this a direction means the sound is on top of the listener.
constexpr float min_direction_length = 1e-6f;

/// A speaker's direction in the listener's frame: x to the right, y up, z behind.
struct speaker
{
    float x;
    float y;
    float z;
    /// Whether it plays directed sound: the low frequency channel does not.
    bool is_directional;
};

constexpr float diagonal = 0.70710678f;
constexpr speaker front_left{-diagonal, 0.0f, -diagonal, true};
constexpr speaker front_right{diagonal, 0.0f, -diagonal, true};
constexpr speaker front_center{0.0f, 0.0f, -1.0f, true};
constexpr speaker low_frequency{0.0f, 0.0f, 0.0f, false};
constexpr speaker back_left{-diagonal, 0.0f, diagonal, true};
constexpr speaker back_right{diagonal, 0.0f, diagonal, true};
constexpr speaker side_left{-1.0f, 0.0f, 0.0f, true};
constexpr speaker side_right{1.0f, 0.0f, 0.0f, true};
constexpr speaker back_center{0.0f, 0.0f, 1.0f, true};

/// The layouts miniaudio's standard channel maps give each channel count above two.
auto get_speaker(std::uint32_t channels, std::uint32_t channel) -> const speaker&
{
    static const speaker layout_3[] = {front_left, front_right, front_center};
    static const speaker layout_4[] = {front_left, front_right, back_left, back_right};
    static const speaker layout_5[] = {front_left, front_right, front_center, back_left, back_right};
    static const speaker layout_6[] = {front_left, front_right, front_center, low_frequency, side_left, side_right};
    static const speaker layout_7[] = {front_left, front_right, front_center, low_frequency, back_center, side_left, side_right};
    static const speaker layout_8[] = {front_left, front_right, front_center, low_frequency, back_left, back_right, side_left, side_right};
    switch(channels)
    {
        case 3:
            return layout_3[channel];
        case 4:
            return layout_4[channel];
        case 5:
            return layout_5[channel];
        case 6:
            return layout_6[channel];
        case 7:
            return layout_7[channel];
        default:
            return layout_8[channel];
    }
}

void compute_stereo_gains(const float3& direction, float* gains)
{
    const float length = std::sqrt(dot(direction, direction));
    // A sound on top of the listener plays as one straight ahead.
    float side = 0.0f;
    float front = 1.0f;
    if(length > min_direction_length)
    {
        const float azimuth = std::atan2(direction[0], -direction[2]);
        const float elevation = std::asin(std::min(std::max(direction[1] / length, -1.0f), 1.0f));
        const float scaled = std::fabs(azimuth) < half_pi ? std::copysign(std::min(std::fabs(azimuth) * front_azimuth_scale, half_pi), azimuth) : azimuth;
        const float level = std::cos(elevation);
        side = std::sin(scaled) * level;
        front = std::cos(scaled) * level;
    }
    gains[0] = std::max(0.5f - stereo_side_gain * side + stereo_front_gain * front, 0.0f);
    gains[1] = std::max(0.5f + stereo_side_gain * side + stereo_front_gain * front, 0.0f);
}

/// Above stereo: each speaker by how much it faces the sound, at constant power.
void compute_surround_gains(const float3& direction, std::uint32_t channels, float* gains)
{
    const float length = std::sqrt(dot(direction, direction));
    float power = 0.0f;
    for(std::uint32_t i = 0; i < channels; ++i)
    {
        const auto& spk = get_speaker(channels, i);
        float gain = 0.0f;
        if(spk.is_directional)
        {
            const float facing = length > min_direction_length ? dot(direction, {{spk.x, spk.y, spk.z}}) / length : 0.0f;
            gain = 0.5f * (1.0f + facing);
            gain *= gain;
        }
        gains[i] = gain;
        power += gain * gain;
    }
    const float scale = power > 0.0f ? 1.0f / std::sqrt(power) : 0.0f;
    for(std::uint32_t i = 0; i < channels; ++i)
    {
        gains[i] *= scale;
    }
}
} // namespace

auto cross(const float3& a, const float3& b) -> float3
{
    return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
}

auto normalized(const float3& value, const float3& fallback) -> float3
{
    const float length = std::sqrt(dot(value, value));
    if(length <= min_direction_length)
    {
        return fallback;
    }
    return {{value[0] / length, value[1] / length, value[2] / length}};
}

auto compute_distance_gain(float distance, float min_distance, float max_distance, float rolloff) -> float
{
    if(max_distance <= min_distance)
    {
        return 1.0f;
    }
    const float gain = 1.0f - rolloff * (distance - min_distance) / (max_distance - min_distance);
    return std::min(std::max(gain, 0.0f), 1.0f);
}

void compute_pan_gains(const float3& direction, std::uint32_t channels, float* gains)
{
    if(channels == 1)
    {
        gains[0] = 1.0f;
    }
    else if(channels == 2)
    {
        compute_stereo_gains(direction, gains);
    }
    else
    {
        compute_surround_gains(direction, channels, gains);
    }
}

auto compute_doppler(const float3& to_source, const float3& listener_velocity, const float3& source_velocity) -> float
{
    const float distance = std::sqrt(dot(to_source, to_source));
    if(distance <= min_direction_length)
    {
        return 1.0f;
    }
    // Each speed counts toward the other: positive closes the gap for the source, and opens it for the listener.
    const float listener_speed = -dot(to_source, listener_velocity) / distance;
    const float source_speed = -dot(to_source, source_velocity) / distance;
    if(listener_speed >= speed_of_sound)
    {
        return min_doppler;
    }
    if(source_speed >= speed_of_sound)
    {
        return max_doppler;
    }
    return std::min(std::max((speed_of_sound - listener_speed) / (speed_of_sound - source_speed), min_doppler), max_doppler);
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
