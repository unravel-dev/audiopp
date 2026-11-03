#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace audio
{
namespace detail
{
namespace miniaudio
{

constexpr float dsp_pi = 3.14159265358979f;

/// Above this reference the high shelf of a filter or effect acts, below that one the low shelf.
constexpr float high_reference_hz = 5000.0f;
constexpr float low_reference_hz = 250.0f;

/// The feedback filters' state falls to this and stops, instead of into slow denormal numbers.
constexpr float denormal_floor = 1e-18f;

//-----------------------------------------------------------------------------
/// A second order filter of one channel, with the Audio EQ Cookbook's shapes.
//-----------------------------------------------------------------------------
class biquad
{
public:
    /// Passes the sound on untouched.
    void set_pass_through();
    /// @param octaves How wide the corner is: narrower rings more.
    void set_low_pass(float frequency, float octaves, float sample_rate);
    /// @param octaves How wide the corner is: narrower rings more.
    void set_high_pass(float frequency, float octaves, float sample_rate);
    /// @param octaves The width of the band, peaking at unity gain.
    void set_band_pass(float frequency, float octaves, float sample_rate);
    /// @param gain The gain at the center, as a ratio.
    /// @param octaves The width of the band in octaves.
    void set_peak(float frequency, float gain, float octaves, float sample_rate);
    /// @param gain The gain below the frequency, as a ratio.
    void set_low_shelf(float frequency, float gain, float slope, float sample_rate);
    /// @param gain The gain above the frequency, as a ratio.
    void set_high_shelf(float frequency, float gain, float slope, float sample_rate);

    auto process(float input) -> float
    {
        const float output = b0_ * input + z1_;
        z1_ = b1_ * input - a1_ * output + z2_;
        z2_ = b2_ * input - a2_ * output;
        if(std::fabs(z1_) < denormal_floor)
        {
            z1_ = 0.0f;
        }
        if(std::fabs(z2_) < denormal_floor)
        {
            z2_ = 0.0f;
        }
        return output;
    }

    /// Forgets the sound so far.
    void reset();

private:
    void set_normalized(double b0, double b1, double b2, double a0, double a1, double a2);

    float b0_{1.0f};
    float b1_{0.0f};
    float b2_{0.0f};
    float a1_{0.0f};
    float a2_{0.0f};
    float z1_{0.0f};
    float z2_{0.0f};
};

//-----------------------------------------------------------------------------
/// A ring buffer that writes one sample at a time and reads any distance back,
/// up to the capacity it was sized for.
//-----------------------------------------------------------------------------
class delay_line
{
public:
    /// Sizes it to hold at least this many samples. Not on the audio thread.
    void resize(std::size_t samples);

    void write(float value)
    {
        buffer_[position_] = value;
        position_ = (position_ + 1) & mask_;
    }

    /// The sample written this many writes ago: 1 is the last one written.
    auto read(std::size_t delay) const -> float
    {
        return buffer_[(position_ - delay) & mask_];
    }

    /// As read, between samples.
    auto read_interpolated(float delay) const -> float
    {
        const auto whole = std::size_t(delay);
        const float fraction = delay - float(whole);
        const float near_sample = read(whole);
        const float far_sample = read(whole + 1);
        return near_sample + (far_sample - near_sample) * fraction;
    }

private:
    std::vector<float> buffer_;
    std::size_t position_{0};
    std::size_t mask_{0};
};

} // namespace miniaudio
} // namespace detail
} // namespace audio
