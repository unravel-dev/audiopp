#pragma once

#include "../effect_impl.h"
#include "effect_processors.h"
#include "spatial.h"

#include <miniaudio.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace audio
{
namespace detail
{
namespace miniaudio
{
class device_impl;

//-----------------------------------------------------------------------------
/// The node sources send to: it mixes their mono sends, runs them through a
/// processor and plays the stereo result on the device's channels. It keeps
/// running without input, because a tail outlives the sound that started it.
//-----------------------------------------------------------------------------
class effect_impl final : public detail::effect_impl
{
public:
    explicit effect_impl(device_impl& device);
    ~effect_impl() override;

    void set(const reverb_settings& settings) override;
    void set(const echo_settings& settings) override;
    void set(const chorus_settings& settings) override;
    void set(const flanger_settings& settings) override;
    void set(const distortion_settings& settings) override;
    void set(const ring_modulator_settings& settings) override;
    void set(const equalizer_settings& settings) override;

    void set_gain(float gain) override;
    auto get_gain() const -> float override;
    auto is_valid() const -> bool override;

    auto get_input_node() -> ma_node*;

private:
    /// The node itself, so miniaudio's callback gets back here from its pointer.
    struct node_data
    {
        /// First: this is what miniaudio's node functions take.
        ma_node_base base{};
        effect_impl* owner{nullptr};
    };

    static void on_process(ma_node* node, const float** frames_in, ma_uint32* frame_count_in, float** frames_out, ma_uint32* frame_count_out);

    template <typename Processor, typename Settings>
    void apply_settings(effect_type type, const Settings& settings);
    void install(std::unique_ptr<effect_processor> processor);
    void delete_retired();

    void process(const float* input, float* output, std::uint32_t frames);
    void take_pending_processor();
    void retire(effect_processor* processor);

    node_data node_{};
    bool is_node_ready_{false};
    float sample_rate_;
    std::uint32_t channels_;

    /// The newest processor, which the main thread sets new settings on.
    effect_processor* latest_{nullptr};
    /// Handed over to the audio thread, and retired by it, without either ever waiting.
    std::atomic<effect_processor*> pending_{nullptr};
    std::atomic<effect_processor*> retired_{nullptr};

    std::atomic<float> gain_{1.0f};

    /// Audio thread only.
    effect_processor* active_{nullptr};
    float applied_gain_{1.0f};
    std::uint32_t silent_frames_{0};
};
} // namespace miniaudio
} // namespace detail
} // namespace audio
