#pragma once

#include "../../effect.h"
#include "dsp.h"
#include "shared_state.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace audio
{
namespace detail
{
namespace miniaudio
{

//-----------------------------------------------------------------------------
/// What an effect does to the sound. The audio thread calls process, and the main
/// thread sets new settings on the typed processors, picked up at the next block.
/// Each follows the meaning of the effect's settings; none is OpenAL's algorithm.
//-----------------------------------------------------------------------------
class effect_processor
{
public:
    virtual ~effect_processor() = default;

    /// @param input Mono input, frames samples.
    /// @param left Receives frames samples.
    /// @param right Receives frames samples.
    virtual void process(const float* input, float* left, float* right, std::uint32_t frames) = 0;

    /// Links the processors the audio thread has retired, until the main thread deletes them.
    effect_processor* next_retired{nullptr};
};

class reverb_processor final : public effect_processor
{
public:
    explicit reverb_processor(float sample_rate);

    void set(const reverb_settings& settings);
    void process(const float* input, float* left, float* right, std::uint32_t frames) override;

private:
    static constexpr std::size_t line_count = 8;
    static constexpr std::size_t diffuser_count = 4;

    void apply(const reverb_settings& settings);

    float sample_rate_;
    shared_value<reverb_settings> pending_;
    biquad input_shelf_;
    delay_line pre_delay_;
    std::array<delay_line, diffuser_count> diffusers_;
    std::array<std::size_t, diffuser_count> diffuser_lengths_{};
    std::array<delay_line, line_count> lines_;
    std::array<std::size_t, line_count> line_lengths_{};
    std::array<float, line_count> line_gains_{};
    std::array<float, line_count> damping_{};
    std::array<float, line_count> damping_states_{};
    std::size_t reflections_delay_{0};
    std::size_t late_delay_{0};
    float gain_{0.0f};
    float reflections_gain_{0.0f};
    float late_gain_{0.0f};
    float diffuser_gain_{0.0f};
};

class echo_processor final : public effect_processor
{
public:
    explicit echo_processor(float sample_rate);

    void set(const echo_settings& settings);
    void process(const float* input, float* left, float* right, std::uint32_t frames) override;

private:
    void apply(const echo_settings& settings);

    float sample_rate_;
    shared_value<echo_settings> pending_;
    delay_line line_;
    biquad damping_;
    std::size_t first_delay_{1};
    std::size_t second_delay_{1};
    float feedback_{0.0f};
    float feedback_sample_{0.0f};
    float first_gains_[2] = {0.0f, 0.0f};
    float second_gains_[2] = {0.0f, 0.0f};
};

/// Chorus and flanger: a copy of the sound whose delay an oscillator moves.
class modulated_delay_processor : public effect_processor
{
public:
    void process(const float* input, float* left, float* right, std::uint32_t frames) override;

protected:
    struct parameters
    {
        effect_waveform waveform{effect_waveform::triangle};
        int phase{0};
        float rate{0.0f};
        float depth{0.0f};
        float feedback{0.0f};
        float delay{0.0f};
    };

    modulated_delay_processor(float sample_rate, float max_delay);

    void set_parameters(const parameters& values);

private:
    void apply(const parameters& values);
    auto get_oscillator(float phase) const -> float;

    float sample_rate_;
    shared_value<parameters> pending_;
    delay_line line_;
    parameters values_{};
    float phase_{0.0f};
    float phase_step_{0.0f};
    float delay_samples_{1.0f};
    float depth_samples_{0.0f};
    float phase_offset_{0.0f};
    std::size_t feedback_delay_{1};
};

class chorus_processor final : public modulated_delay_processor
{
public:
    explicit chorus_processor(float sample_rate);

    void set(const chorus_settings& settings);
};

class flanger_processor final : public modulated_delay_processor
{
public:
    explicit flanger_processor(float sample_rate);

    void set(const flanger_settings& settings);
};

class distortion_processor final : public effect_processor
{
public:
    explicit distortion_processor(float sample_rate);

    void set(const distortion_settings& settings);
    void process(const float* input, float* left, float* right, std::uint32_t frames) override;

private:
    void apply(const distortion_settings& settings);

    float sample_rate_;
    shared_value<distortion_settings> pending_;
    biquad low_pass_;
    biquad band_pass_;
    float hardness_{0.0f};
    float gain_{0.0f};
};

class ring_modulator_processor final : public effect_processor
{
public:
    explicit ring_modulator_processor(float sample_rate);

    void set(const ring_modulator_settings& settings);
    void process(const float* input, float* left, float* right, std::uint32_t frames) override;

private:
    void apply(const ring_modulator_settings& settings);

    float sample_rate_;
    shared_value<ring_modulator_settings> pending_;
    biquad high_pass_;
    effect_waveform waveform_{effect_waveform::sinusoid};
    float phase_{0.0f};
    float phase_step_{0.0f};
    float gain_{1.0f};
};

class equalizer_processor final : public effect_processor
{
public:
    explicit equalizer_processor(float sample_rate);

    void set(const equalizer_settings& settings);
    void process(const float* input, float* left, float* right, std::uint32_t frames) override;

private:
    void apply(const equalizer_settings& settings);

    float sample_rate_;
    shared_value<equalizer_settings> pending_;
    biquad low_;
    biquad mid1_;
    biquad mid2_;
    biquad high_;
    float gain_{1.0f};
};

} // namespace miniaudio
} // namespace detail
} // namespace audio
