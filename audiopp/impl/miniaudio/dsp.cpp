#include "dsp.h"

#include <algorithm>

namespace audio
{
namespace detail
{
namespace miniaudio
{

namespace
{
/// The frequency in radians per sample, kept below half the rate, where the formulas break down.
auto get_omega(float frequency, float sample_rate) -> double
{
    return 2.0 * double(dsp_pi) * double(std::min(std::max(frequency, 1.0f), sample_rate * 0.49f)) / double(sample_rate);
}

/// The Cookbook's alpha for a width in octaves.
auto get_alpha(double omega, float octaves) -> double
{
    const double sin_omega = std::sin(omega);
    return sin_omega * std::sinh(std::log(2.0) * 0.5 * double(octaves) * omega / sin_omega);
}
} // namespace

void biquad::set_pass_through()
{
    set_normalized(1.0, 0.0, 0.0, 1.0, 0.0, 0.0);
}

void biquad::set_low_pass(float frequency, float octaves, float sample_rate)
{
    const double omega = get_omega(frequency, sample_rate);
    const double cos_omega = std::cos(omega);
    const double alpha = get_alpha(omega, octaves);
    set_normalized((1.0 - cos_omega) * 0.5, 1.0 - cos_omega, (1.0 - cos_omega) * 0.5, 1.0 + alpha, -2.0 * cos_omega, 1.0 - alpha);
}

void biquad::set_high_pass(float frequency, float octaves, float sample_rate)
{
    const double omega = get_omega(frequency, sample_rate);
    const double cos_omega = std::cos(omega);
    const double alpha = get_alpha(omega, octaves);
    set_normalized((1.0 + cos_omega) * 0.5, -(1.0 + cos_omega), (1.0 + cos_omega) * 0.5, 1.0 + alpha, -2.0 * cos_omega, 1.0 - alpha);
}

void biquad::set_band_pass(float frequency, float octaves, float sample_rate)
{
    const double omega = get_omega(frequency, sample_rate);
    const double alpha = get_alpha(omega, octaves);
    set_normalized(alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * std::cos(omega), 1.0 - alpha);
}

void biquad::set_peak(float frequency, float gain, float octaves, float sample_rate)
{
    const double omega = get_omega(frequency, sample_rate);
    const double amplitude = std::sqrt(double(gain));
    const double alpha = get_alpha(omega, octaves);
    set_normalized(1.0 + alpha * amplitude,
                   -2.0 * std::cos(omega),
                   1.0 - alpha * amplitude,
                   1.0 + alpha / amplitude,
                   -2.0 * std::cos(omega),
                   1.0 - alpha / amplitude);
}

void biquad::set_low_shelf(float frequency, float gain, float slope, float sample_rate)
{
    const double omega = get_omega(frequency, sample_rate);
    const double cos_omega = std::cos(omega);
    const double amplitude = std::sqrt(double(gain));
    const double alpha = std::sin(omega) * 0.5 * std::sqrt((amplitude + 1.0 / amplitude) * (1.0 / double(slope) - 1.0) + 2.0);
    const double root = 2.0 * std::sqrt(amplitude) * alpha;
    set_normalized(amplitude * ((amplitude + 1.0) - (amplitude - 1.0) * cos_omega + root),
                   2.0 * amplitude * ((amplitude - 1.0) - (amplitude + 1.0) * cos_omega),
                   amplitude * ((amplitude + 1.0) - (amplitude - 1.0) * cos_omega - root),
                   (amplitude + 1.0) + (amplitude - 1.0) * cos_omega + root,
                   -2.0 * ((amplitude - 1.0) + (amplitude + 1.0) * cos_omega),
                   (amplitude + 1.0) + (amplitude - 1.0) * cos_omega - root);
}

void biquad::set_high_shelf(float frequency, float gain, float slope, float sample_rate)
{
    const double omega = get_omega(frequency, sample_rate);
    const double cos_omega = std::cos(omega);
    const double amplitude = std::sqrt(double(gain));
    const double alpha = std::sin(omega) * 0.5 * std::sqrt((amplitude + 1.0 / amplitude) * (1.0 / double(slope) - 1.0) + 2.0);
    const double root = 2.0 * std::sqrt(amplitude) * alpha;
    set_normalized(amplitude * ((amplitude + 1.0) + (amplitude - 1.0) * cos_omega + root),
                   -2.0 * amplitude * ((amplitude - 1.0) + (amplitude + 1.0) * cos_omega),
                   amplitude * ((amplitude + 1.0) + (amplitude - 1.0) * cos_omega - root),
                   (amplitude + 1.0) - (amplitude - 1.0) * cos_omega + root,
                   2.0 * ((amplitude - 1.0) - (amplitude + 1.0) * cos_omega),
                   (amplitude + 1.0) - (amplitude - 1.0) * cos_omega - root);
}

void biquad::reset()
{
    z1_ = 0.0f;
    z2_ = 0.0f;
}

void biquad::set_normalized(double b0, double b1, double b2, double a0, double a1, double a2)
{
    b0_ = float(b0 / a0);
    b1_ = float(b1 / a0);
    b2_ = float(b2 / a0);
    a1_ = float(a1 / a0);
    a2_ = float(a2 / a0);
}

void delay_line::resize(std::size_t samples)
{
    std::size_t capacity = 2;
    while(capacity < samples + 2)
    {
        capacity *= 2;
    }
    buffer_.assign(capacity, 0.0f);
    position_ = 0;
    mask_ = capacity - 1;
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
