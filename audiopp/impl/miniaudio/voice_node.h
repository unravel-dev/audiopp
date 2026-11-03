#pragma once

#include "../source_impl.h"
#include "dsp.h"
#include "shared_state.h"
#include "spatial.h"

#include <miniaudio.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace audio
{
namespace detail
{
namespace miniaudio
{

/// What a voice sends down one effect send. A null node ends it; the main thread owns the attachment.
struct shared_send
{
    /// Whether an effect reads this send's bus: nothing is written to one no effect reads.
    std::atomic<bool> is_attached{false};
    std::atomic<float> gain{0.0f};
    atomic_filter filter{};
};

//-----------------------------------------------------------------------------
/// The node every sound plays through: it reads the sound after ma_sound has
/// resampled it, and writes the channels the listener hears on its first output
/// bus and a mono copy for each effect send on the others.
//
/// It holds the panner, the distance attenuation and the Doppler shift instead of
/// ma_sound's spatializer, whose pan law cannot match OpenAL's loudness: it lowers
/// a sound in the center by 6 dB and keeps 0.2 on the far side.
//-----------------------------------------------------------------------------
class voice_node
{
public:
    voice_node(ma_engine& engine,
               ma_sound& sound,
               std::uint32_t channels_in,
               std::uint32_t sample_rate_in,
               const shared_source& source,
               const shared_listener& listener,
               const std::array<shared_send, max_effect_sends>& sends);
    ~voice_node();

    voice_node(const voice_node& rhs) = delete;
    voice_node& operator=(const voice_node& rhs) = delete;

    auto get_node() -> ma_node*;
    /// The output bus of an effect send.
    static auto get_send_bus(std::size_t index) -> std::uint32_t;

    auto is_valid() const -> bool;

    /// Sets the sound's playback rate, before it starts: from then on the audio thread does.
    void apply_pitch(float pitch);

private:
    /// One output bus's gains and filter. Audio thread only.
    struct bus_state
    {
        /// The gain each channel ended the last block on.
        std::array<float, max_output_channels> gains{};
        std::array<biquad, max_output_channels> low_shelves{};
        std::array<biquad, max_output_channels> high_shelves{};
        filter_settings filter{};
        bool is_filtered{false};
    };

    static void on_process(ma_node* node, const float** frames_in, ma_uint32* frame_count_in, float** frames_out, ma_uint32* frame_count_out);

    void process(const float* input, float** outputs, std::uint32_t frames);
    void update_targets();
    void update_filter(bus_state& bus, std::uint32_t channels, const atomic_filter& filter);
    void write_direct(const float* input, float* output, std::uint32_t frames);
    void write_send(const float* input, float* output, std::size_t index, std::uint32_t frames);
    void update_pitch();

    /// First: this is what miniaudio's node functions take.
    ma_node_base base_{};
    bool is_valid_{false};

    ma_sound& sound_;
    std::uint32_t channels_in_;
    std::uint32_t channels_out_;
    float sample_rate_;
    float rate_ratio_;
    const shared_source& source_;
    const shared_listener& listener_;
    const std::array<shared_send, max_effect_sends>& sends_;

    /// Audio thread only.
    bus_state direct_{};
    std::array<bus_state, max_effect_sends> send_states_{};
    std::array<float, max_output_channels> direct_targets_{};
    /// Each output's share of the sound, and the direction it was worked out for: a sound that has not
    /// moved keeps it, which saves the trigonometry on every block.
    std::array<float, max_output_channels> pan_gains_{};
    float3 panned_direction_{};
    std::array<float, max_effect_sends> send_targets_{};
    float applied_pitch_{0.0f};
    /// The first block starts on its targets: nothing has played yet to ramp from.
    bool has_played_{false};
};

} // namespace miniaudio
} // namespace detail
} // namespace audio
