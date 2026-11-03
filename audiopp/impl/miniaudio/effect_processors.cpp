#include "effect_processors.h"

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
template <typename T>
auto clamp(T value, T low, T high) -> T
{
    return std::min(std::max(value, low), high);
}

auto to_samples(float seconds, float sample_rate) -> std::size_t
{
    return std::size_t(seconds * sample_rate + 0.5f);
}

/// Advances an oscillator's phase, which runs from 0 to 1.
auto advance(float phase, float step) -> float
{
    phase += step;
    return phase >= 1.0f ? phase - 1.0f : phase;
}

// Reverb -------------------------------------------------------------------------------------------------------------

/// Each feedback line's length in seconds at full density: lengths that share no factor keep the
/// tail's resonances from lining up.
constexpr float line_seconds[] = {0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0530f, 0.0593f, 0.0617f, 0.0679f};
/// Lowest density keeps this share of those lengths: the tail thins out and reads as a smaller room.
constexpr float min_density_scale = 0.4f;

/// The diffusers' lengths in seconds, which smear the sound before the tail starts.
constexpr float diffuser_seconds[] = {0.00477f, 0.00359f, 0.01273f, 0.00931f};
constexpr float max_diffuser_gain = 0.7f;

/// The reflections' seconds after the first, with their share of the gain.
constexpr float reflection_seconds[] = {0.0f, 0.0051f, 0.0113f, 0.0179f};
constexpr float reflection_gains[] = {1.0f, 0.85f, 0.7f, 0.55f};

/// The longest pre-delay the settings allow, with the reflections after it.
constexpr float max_pre_delay_seconds = 0.3f + 0.1f + 0.0179f + 0.002f;

/// The feedback matrix's scale: 2/N makes it a Householder reflection, which keeps every line's energy.
constexpr float matrix_scale = 2.0f / 8.0f;

/// Levels that bring a room to OpenAL Soft's, measured against it.
constexpr float reflections_level = 0.73f;
constexpr float late_level = 1.24f;

/// The one-pole coefficient whose gain at the reference frequency is `ratio`, 0 passes everything.
auto solve_damping(float ratio, float sample_rate) -> float
{
    if(ratio >= 1.0f)
    {
        return 0.0f;
    }
    const float cos_omega = std::cos(2.0f * dsp_pi * high_reference_hz / sample_rate);
    const float ratio_squared = ratio * ratio;
    const float b = 1.0f - ratio_squared * cos_omega;
    const float a = 1.0f - ratio_squared;
    const float root = std::sqrt(std::max(b * b - a * a, 0.0f));
    return clamp((b - root) / a, 0.0f, 0.98f);
}

// Modulated delays ---------------------------------------------------------------------------------------------------

constexpr float max_chorus_delay = 0.016f;
constexpr float max_flanger_delay = 0.004f;
constexpr float modulation_margin_samples = 4.0f;
/// One mono sound plays on both sides, so each is 3 dB down.
constexpr float modulated_delay_level = 0.70710678f;

// Distortion ---------------------------------------------------------------------------------------------------------

/// It runs at four times the rate, because clipping makes harmonics that would otherwise alias.
constexpr std::uint32_t distortion_oversampling = 4;
/// The width of the low-pass corner in front of the clipping.
constexpr float distortion_low_pass_octaves = 0.746f;
/// A band's width in hertz over its center, for its width in octaves.
constexpr float band_width_scale = 0.67f;
/// Keeps the hardness finite at full edge.
constexpr float max_edge = 0.99f;

// Ring modulator -----------------------------------------------------------------------------------------------------

/// How narrow the high-pass corner is: it rings a little just above the cutoff.
constexpr float ring_high_pass_octaves = 0.75f;
/// The lowest cutoff, as a share of the rate.
constexpr float ring_min_cutoff = 1.0f / 512.0f;

// Equalizer ----------------------------------------------------------------------------------------------------------

/// The shelves' slope.
constexpr float equalizer_slope = 0.75f;

/// What a mono effect plays on each stereo channel: the level of a sound straight ahead, which
/// compute_pan_gains gives, so an effect sits in the mix like a sound in front of the listener.
auto get_center_gain() -> float
{
    float gains[2] = {};
    compute_pan_gains({{0.0f, 0.0f, -1.0f}}, 2, gains);
    return gains[0];
}

} // namespace

// Reverb -------------------------------------------------------------------------------------------------------------

reverb_processor::reverb_processor(float sample_rate)
    : sample_rate_(sample_rate)
{
    pre_delay_.resize(to_samples(max_pre_delay_seconds, sample_rate));
    for(std::size_t i = 0; i < diffuser_count; ++i)
    {
        diffuser_lengths_[i] = to_samples(diffuser_seconds[i], sample_rate);
        diffusers_[i].resize(diffuser_lengths_[i]);
    }
    for(std::size_t i = 0; i < line_count; ++i)
    {
        lines_[i].resize(to_samples(line_seconds[i], sample_rate));
    }
    apply(reverb_settings{});
}

void reverb_processor::set(const reverb_settings& settings)
{
    pending_.store(settings);
}

void reverb_processor::apply(const reverb_settings& settings)
{
    const float density = clamp(settings.density, 0.0f, 1.0f);
    const float length_scale = min_density_scale + (1.0f - min_density_scale) * density;
    const float decay_time = clamp(settings.decay_time, 0.1f, 20.0f);
    const float high_ratio = clamp(settings.decay_high_ratio, 0.1f, 2.0f);

    gain_ = clamp(settings.gain, 0.0f, 1.0f);
    const float high_gain = std::max(clamp(settings.gain_high, 0.0f, 1.0f), 0.001f);
    input_shelf_.set_high_shelf(high_reference_hz, high_gain * high_gain, 1.0f, sample_rate_);
    reflections_gain_ = clamp(settings.reflections_gain, 0.0f, 3.16f) * reflections_level;
    reflections_delay_ = to_samples(clamp(settings.reflections_delay, 0.0f, 0.3f), sample_rate_);
    late_delay_ = reflections_delay_ + to_samples(clamp(settings.late_delay, 0.0f, 0.1f), sample_rate_);
    diffuser_gain_ = clamp(settings.diffusion, 0.0f, 1.0f) * max_diffuser_gain;

    float total_seconds = 0.0f;
    for(std::size_t i = 0; i < line_count; ++i)
    {
        const float seconds = line_seconds[i] * length_scale;
        total_seconds += seconds;
        line_lengths_[i] = std::max(to_samples(seconds, sample_rate_), std::size_t(1));
        // Each pass through a line falls by its share of 60 dB over the decay time.
        const float gain = std::pow(10.0f, -3.0f * seconds / decay_time);
        const float high_gain = std::pow(10.0f, -3.0f * seconds / (decay_time * high_ratio));
        line_gains_[i] = gain;
        damping_[i] = solve_damping(high_gain / gain, sample_rate_);
    }
    // A tail's energy grows with how long it lasts and how often its lines feed back. Dividing that
    // out keeps the level the settings ask for, whatever the decay time and density.
    late_gain_ = clamp(settings.late_gain, 0.0f, 10.0f) * late_level * std::sqrt(total_seconds / (float(line_count) * decay_time));
}

void reverb_processor::process(const float* input, float* left, float* right, std::uint32_t frames)
{
    reverb_settings settings;
    if(pending_.try_load(settings))
    {
        apply(settings);
    }
    std::array<float, line_count> line_outputs;
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        pre_delay_.write(input_shelf_.process(input[frame]) * gain_);

        float early_left = 0.0f;
        float early_right = 0.0f;
        for(std::size_t i = 0; i < 4; ++i)
        {
            const auto tap = reflections_delay_ + to_samples(reflection_seconds[i], sample_rate_) + 1;
            const float sample = pre_delay_.read(tap) * reflection_gains[i];
            (i % 2 == 0 ? early_left : early_right) += sample;
        }

        float diffused = pre_delay_.read(late_delay_ + 1);
        for(std::size_t i = 0; i < diffuser_count; ++i)
        {
            const float delayed = diffusers_[i].read(diffuser_lengths_[i]);
            const float output = delayed - diffuser_gain_ * diffused;
            diffusers_[i].write(diffused + diffuser_gain_ * output);
            diffused = output;
        }

        float sum = 0.0f;
        for(std::size_t i = 0; i < line_count; ++i)
        {
            const float delayed = lines_[i].read(line_lengths_[i]);
            damping_states_[i] = delayed + (damping_states_[i] - delayed) * damping_[i];
            if(std::fabs(damping_states_[i]) < denormal_floor)
            {
                damping_states_[i] = 0.0f;
            }
            line_outputs[i] = damping_states_[i] * line_gains_[i];
            sum += line_outputs[i];
        }
        const float reflected = sum * matrix_scale;
        for(std::size_t i = 0; i < line_count; ++i)
        {
            lines_[i].write(line_outputs[i] - reflected + diffused);
        }

        // Two orthogonal mixes of the lines, so left and right share a level but not a waveform.
        const float late_left = line_outputs[0] + line_outputs[1] + line_outputs[2] + line_outputs[3] -
                                line_outputs[4] - line_outputs[5] - line_outputs[6] - line_outputs[7];
        const float late_right = line_outputs[0] - line_outputs[1] + line_outputs[2] - line_outputs[3] +
                                 line_outputs[4] - line_outputs[5] + line_outputs[6] - line_outputs[7];
        left[frame] = early_left * reflections_gain_ + late_left * late_gain_;
        right[frame] = early_right * reflections_gain_ + late_right * late_gain_;
    }
}

// Echo ---------------------------------------------------------------------------------------------------------------

echo_processor::echo_processor(float sample_rate)
    : sample_rate_(sample_rate)
{
    // The longest two delays the settings allow, one after the other.
    line_.resize(to_samples(0.207f + 0.404f, sample_rate) + 2);
    apply(echo_settings{});
}

void echo_processor::set(const echo_settings& settings)
{
    pending_.store(settings);
}

void echo_processor::apply(const echo_settings& settings)
{
    first_delay_ = to_samples(clamp(settings.delay, 0.0f, 0.207f), sample_rate_) + 1;
    second_delay_ = first_delay_ + to_samples(clamp(settings.second_delay, 0.0f, 0.404f), sample_rate_);
    feedback_ = clamp(settings.feedback, 0.0f, 1.0f);
    const float high_gain = std::max(1.0f - clamp(settings.damping, 0.0f, 0.99f), 0.0625f);
    damping_.set_high_shelf(high_reference_hz, high_gain * high_gain, 1.0f, sample_rate_);

    // A spread of 1 puts the first repeat hard left and the second hard right, a spread of -1 the other way round.
    const float side = clamp(settings.spread, -1.0f, 1.0f);
    const float angle = std::asin(side);
    compute_pan_gains({{-std::sin(angle), 0.0f, -std::cos(angle)}}, 2, first_gains_);
    compute_pan_gains({{std::sin(angle), 0.0f, -std::cos(angle)}}, 2, second_gains_);
}

void echo_processor::process(const float* input, float* left, float* right, std::uint32_t frames)
{
    echo_settings settings;
    if(pending_.try_load(settings))
    {
        apply(settings);
    }
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        line_.write(input[frame] + feedback_sample_);
        const float first = line_.read(first_delay_);
        const float second = line_.read(second_delay_);
        left[frame] = first * first_gains_[0] + second * second_gains_[0];
        right[frame] = first * first_gains_[1] + second * second_gains_[1];
        feedback_sample_ = damping_.process(second) * feedback_;
    }
}

// Modulated delays ---------------------------------------------------------------------------------------------------

modulated_delay_processor::modulated_delay_processor(float sample_rate, float max_delay)
    : sample_rate_(sample_rate)
{
    // The delay can double at full depth.
    line_.resize(std::size_t(2.0f * max_delay * sample_rate + modulation_margin_samples));
}

void modulated_delay_processor::set_parameters(const parameters& values)
{
    pending_.store(values);
}

void modulated_delay_processor::apply(const parameters& values)
{
    values_ = values;
    phase_step_ = clamp(values.rate, 0.0f, 10.0f) / sample_rate_;
    delay_samples_ = std::max(values.delay * sample_rate_, 1.0f);
    depth_samples_ = std::min(clamp(values.depth, 0.0f, 1.0f) * delay_samples_, delay_samples_ - 1.0f);
    phase_offset_ = float(clamp(values.phase, -180, 180)) / 360.0f;
    feedback_delay_ = std::max(std::size_t(delay_samples_ + 0.5f), std::size_t(1));
}

auto modulated_delay_processor::get_oscillator(float phase) const -> float
{
    if(values_.waveform == effect_waveform::sinusoid)
    {
        return std::sin(2.0f * dsp_pi * phase);
    }
    return phase < 0.5f ? 4.0f * phase - 1.0f : 3.0f - 4.0f * phase;
}

void modulated_delay_processor::process(const float* input, float* left, float* right, std::uint32_t frames)
{
    parameters values;
    if(pending_.try_load(values))
    {
        apply(values);
    }
    const float feedback = clamp(values_.feedback, -1.0f, 1.0f);
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        // The taps drift, while the feedback comes from where they drift around, so that the comb
        // it makes stays put under them.
        float right_phase = phase_ + phase_offset_;
        right_phase = right_phase < 0.0f ? right_phase + 1.0f : (right_phase >= 1.0f ? right_phase - 1.0f : right_phase);
        const float left_delay = delay_samples_ + depth_samples_ * get_oscillator(phase_);
        const float right_delay = delay_samples_ + depth_samples_ * get_oscillator(right_phase);
        line_.write(input[frame] + line_.read(feedback_delay_) * feedback);
        left[frame] = line_.read_interpolated(std::max(left_delay, 1.0f)) * modulated_delay_level;
        right[frame] = line_.read_interpolated(std::max(right_delay, 1.0f)) * modulated_delay_level;
        phase_ = advance(phase_, phase_step_);
    }
}

chorus_processor::chorus_processor(float sample_rate)
    : modulated_delay_processor(sample_rate, max_chorus_delay)
{
    set(chorus_settings{});
}

void chorus_processor::set(const chorus_settings& settings)
{
    parameters values;
    values.waveform = settings.waveform;
    values.phase = settings.phase;
    values.rate = settings.rate;
    values.depth = settings.depth;
    values.feedback = settings.feedback;
    values.delay = clamp(settings.delay, 0.0f, max_chorus_delay);
    set_parameters(values);
}

flanger_processor::flanger_processor(float sample_rate)
    : modulated_delay_processor(sample_rate, max_flanger_delay)
{
    set(flanger_settings{});
}

void flanger_processor::set(const flanger_settings& settings)
{
    parameters values;
    values.waveform = settings.waveform;
    values.phase = settings.phase;
    values.rate = settings.rate;
    values.depth = settings.depth;
    values.feedback = settings.feedback;
    values.delay = clamp(settings.delay, 0.0f, max_flanger_delay);
    set_parameters(values);
}

// Distortion ---------------------------------------------------------------------------------------------------------

distortion_processor::distortion_processor(float sample_rate)
    : sample_rate_(sample_rate)
{
    apply(distortion_settings{});
}

void distortion_processor::set(const distortion_settings& settings)
{
    pending_.store(settings);
}

void distortion_processor::apply(const distortion_settings& settings)
{
    const float edge = std::min(std::sin(dsp_pi * 0.5f * clamp(settings.edge, 0.0f, 1.0f)), max_edge);
    hardness_ = 2.0f * edge / (1.0f - edge);
    gain_ = clamp(settings.gain, 0.01f, 1.0f) * get_center_gain();
    const float oversampled_rate = sample_rate_ * float(distortion_oversampling);
    low_pass_.set_low_pass(clamp(settings.lowpass_cutoff, 80.0f, 24000.0f), distortion_low_pass_octaves, oversampled_rate);
    const float center = clamp(settings.band_center, 80.0f, 24000.0f);
    const float width = clamp(settings.band_width, 80.0f, 24000.0f);
    band_pass_.set_band_pass(center, width / (center * band_width_scale), oversampled_rate);
}

void distortion_processor::process(const float* input, float* left, float* right, std::uint32_t frames)
{
    distortion_settings settings;
    if(pending_.try_load(settings))
    {
        apply(settings);
    }
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        float output = 0.0f;
        for(std::uint32_t step = 0; step < distortion_oversampling; ++step)
        {
            // One sample and then silence, scaled to keep the power: the low-pass smooths it out.
            float sample = low_pass_.process(step == 0 ? input[frame] * float(distortion_oversampling) : 0.0f);
            // Three rounds of the shaper bend the wave without boosting it, ending inverted.
            sample = (1.0f + hardness_) * sample / (1.0f + hardness_ * std::fabs(sample));
            sample = (1.0f + hardness_) * sample / (1.0f + hardness_ * std::fabs(sample));
            sample = -(1.0f + hardness_) * sample / (1.0f + hardness_ * std::fabs(sample));
            sample = band_pass_.process(sample);
            if(step == 0)
            {
                output = sample;
            }
        }
        output *= gain_;
        left[frame] = output;
        right[frame] = output;
    }
}

// Ring modulator -----------------------------------------------------------------------------------------------------

ring_modulator_processor::ring_modulator_processor(float sample_rate)
    : sample_rate_(sample_rate)
{
    apply(ring_modulator_settings{});
}

void ring_modulator_processor::set(const ring_modulator_settings& settings)
{
    pending_.store(settings);
}

void ring_modulator_processor::apply(const ring_modulator_settings& settings)
{
    waveform_ = settings.waveform;
    phase_step_ = clamp(settings.frequency, 0.0f, 8000.0f) / sample_rate_;
    high_pass_.set_high_pass(std::max(clamp(settings.highpass_cutoff, 0.0f, 24000.0f), sample_rate_ * ring_min_cutoff), ring_high_pass_octaves, sample_rate_);
    gain_ = get_center_gain();
}

void ring_modulator_processor::process(const float* input, float* left, float* right, std::uint32_t frames)
{
    ring_modulator_settings settings;
    if(pending_.try_load(settings))
    {
        apply(settings);
    }
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        float tone = 0.0f;
        switch(waveform_)
        {
            case effect_waveform::sawtooth:
                tone = 2.0f * phase_ - 1.0f;
                break;
            case effect_waveform::square:
                tone = phase_ < 0.5f ? 1.0f : -1.0f;
                break;
            default:
                tone = std::sin(2.0f * dsp_pi * phase_);
                break;
        }
        phase_ = advance(phase_, phase_step_);
        const float output = high_pass_.process(input[frame]) * tone * gain_;
        left[frame] = output;
        right[frame] = output;
    }
}

// Equalizer ----------------------------------------------------------------------------------------------------------

equalizer_processor::equalizer_processor(float sample_rate)
    : sample_rate_(sample_rate)
{
    apply(equalizer_settings{});
}

void equalizer_processor::set(const equalizer_settings& settings)
{
    pending_.store(settings);
}

void equalizer_processor::apply(const equalizer_settings& settings)
{
    low_.set_low_shelf(clamp(settings.low_cutoff, 50.0f, 800.0f), clamp(settings.low_gain, 0.126f, 7.943f), equalizer_slope, sample_rate_);
    mid1_.set_peak(clamp(settings.mid1_center, 200.0f, 3000.0f), clamp(settings.mid1_gain, 0.126f, 7.943f), clamp(settings.mid1_width, 0.01f, 1.0f), sample_rate_);
    mid2_.set_peak(clamp(settings.mid2_center, 1000.0f, 8000.0f), clamp(settings.mid2_gain, 0.126f, 7.943f), clamp(settings.mid2_width, 0.01f, 1.0f), sample_rate_);
    high_.set_high_shelf(clamp(settings.high_cutoff, 4000.0f, 16000.0f), clamp(settings.high_gain, 0.126f, 7.943f), equalizer_slope, sample_rate_);
    gain_ = get_center_gain();
}

void equalizer_processor::process(const float* input, float* left, float* right, std::uint32_t frames)
{
    equalizer_settings settings;
    if(pending_.try_load(settings))
    {
        apply(settings);
    }
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        const float output = high_.process(mid2_.process(mid1_.process(low_.process(input[frame])))) * gain_;
        left[frame] = output;
        right[frame] = output;
    }
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
