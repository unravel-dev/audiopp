#pragma once

#include <audiopp/library.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace test
{

constexpr float PI = 3.14159265358979f;
constexpr std::uint32_t SAMPLE_RATE = 48000;
constexpr std::uint32_t CHANNELS = 2;

/// Mono or stereo 16-bit samples of a sine.
inline auto make_sine(float frequency, float seconds, std::uint32_t sample_rate = SAMPLE_RATE, std::uint8_t channels = 1, float amplitude = 0.5f)
    -> audio::sound_data
{
    const auto frames = std::size_t(seconds * float(sample_rate));
    audio::sound_data sine;
    sine.info.sample_rate = sample_rate;
    sine.info.bits_per_sample = 16;
    sine.info.channels = channels;
    sine.info.frames = frames;
    sine.info.duration = audio::duration_t(frames / double(sample_rate));
    sine.data.resize(frames * channels * sizeof(std::int16_t));
    auto* samples = reinterpret_cast<std::int16_t*>(sine.data.data());
    for(std::size_t i = 0; i < frames; ++i)
    {
        const auto value = std::int16_t(std::sin(2.0f * PI * frequency * float(i) / float(sample_rate)) * amplitude * 32767.0f);
        for(std::uint8_t c = 0; c < channels; ++c)
        {
            samples[i * channels + c] = value;
        }
    }
    return sine;
}

/// One full-scale sample and then silence: what an effect does to it is its impulse response.
inline auto make_impulse(float seconds, std::uint32_t sample_rate = SAMPLE_RATE) -> audio::sound_data
{
    auto impulse = make_sine(0.0f, seconds, sample_rate);
    reinterpret_cast<std::int16_t*>(impulse.data.data())[0] = 32767;
    return impulse;
}

/// Rendered stereo sound.
struct rendered
{
    std::vector<float> left;
    std::vector<float> right;
};

/// Renders offline without keeping the first frames, which skips resampler start-up and gain ramps.
inline auto render(audio::device& device, float seconds, float skip_seconds = 0.0f) -> rendered
{
    const auto skip = std::size_t(skip_seconds * float(device.get_sample_rate()));
    const auto frames = std::size_t(seconds * float(device.get_sample_rate()));
    const auto block = std::size_t(1024);
    std::vector<float> buffer(block * CHANNELS);
    rendered result;
    result.left.reserve(frames);
    result.right.reserve(frames);
    std::size_t done = 0;
    while(done < skip + frames)
    {
        const auto count = std::min(block, skip + frames - done);
        device.render(buffer.data(), count);
        for(std::size_t i = 0; i < count; ++i)
        {
            if(done + i >= skip)
            {
                result.left.push_back(buffer[i * CHANNELS]);
                result.right.push_back(buffer[i * CHANNELS + 1]);
            }
        }
        done += count;
    }
    return result;
}

inline auto rms(const std::vector<float>& samples, std::size_t begin = 0, std::size_t end = std::size_t(-1)) -> float
{
    end = std::min(end, samples.size());
    if(begin >= end)
    {
        return 0.0f;
    }
    double sum = 0.0;
    for(std::size_t i = begin; i < end; ++i)
    {
        sum += double(samples[i]) * double(samples[i]);
    }
    return float(std::sqrt(sum / double(end - begin)));
}

inline auto peak(const std::vector<float>& samples) -> float
{
    float result = 0.0f;
    for(const float sample : samples)
    {
        result = std::max(result, std::fabs(sample));
    }
    return result;
}

inline auto to_db(float gain) -> float
{
    return 20.0f * std::log10(std::max(gain, 1e-6f));
}

/// The level of one frequency in the samples, as the amplitude of a sine there.
inline auto level_at(const std::vector<float>& samples, float frequency, std::uint32_t sample_rate = SAMPLE_RATE) -> float
{
    const double omega = 2.0 * 3.14159265358979323846 * double(frequency) / double(sample_rate);
    double real = 0.0;
    double imaginary = 0.0;
    const auto count = samples.size();
    for(std::size_t i = 0; i < count; ++i)
    {
        // A Hann window, so a frequency between bins does not leak.
        const double window = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * double(i) / double(count));
        real += double(samples[i]) * window * std::cos(omega * double(i));
        imaginary += double(samples[i]) * window * std::sin(omega * double(i));
    }
    return float(4.0 * std::sqrt(real * real + imaginary * imaginary) / double(count));
}

/// An offline device of one backend, which every test opens for itself.
inline auto make_offline_config(audio::backend_type backend) -> audio::device_config
{
    audio::device_config config;
    config.backend = backend;
    config.is_offline = true;
    config.offline_sample_rate = SAMPLE_RATE;
    config.offline_channels = CHANNELS;
    return config;
}

/// A device that plays to nothing at real time, for what needs time to pass by itself.
inline auto make_null_config(audio::backend_type backend) -> audio::device_config
{
    audio::device_config config;
    config.backend = backend;
    config.id = audio::null_device_id;
    return config;
}

/// Puts a listener at the origin facing +Z with +Y up, the way the engine sends it.
inline void face_forward(audio::listener& listener)
{
    listener.set_position({{0.0f, 0.0f, 0.0f}});
    listener.set_orientation({{0.0f, 0.0f, 1.0f}}, {{0.0f, 1.0f, 0.0f}});
}

void run_backend_tests(audio::backend_type backend, const std::string& data_path);
void run_effect_tests(audio::backend_type backend);
void run_parity_tests();
void run_effect_parity_tests();
void run_bench();
void run_realtime_bench();

} // namespace test
