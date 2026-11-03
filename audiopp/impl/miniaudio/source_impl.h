#pragma once

#include "../source_impl.h"
#include "voice_node.h"

#include <miniaudio.h>

#include <array>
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
/// A source remembers everything set on it, and plays through a voice that exists
/// from a bind until the sound starts over: ma_sound needs the format up front,
/// and a fresh voice is the only one with no samples left over from before.
//-----------------------------------------------------------------------------
class source_impl final : public detail::source_impl
{
public:
    explicit source_impl(device_impl& device);
    ~source_impl() override;

    auto is_valid() const -> bool override;

    auto bind(sound_impl& sound) -> bool override;
    void unbind() override;
    auto has_bound_sound() const -> bool override;
    auto get_bound_sound_uid() const -> uintptr_t override;
    auto get_bound_sound_info() const -> const sound_info& override;

    void set_loop(bool on) override;
    auto is_looping() const -> bool override;
    void set_volume(float volume) override;
    auto get_volume() const -> float override;
    void set_pitch(float pitch) override;
    auto get_pitch() const -> float override;
    void set_position(const float3& position) override;
    void set_velocity(const float3& velocity) override;
    void set_orientation(const float3& direction, const float3& up) override;
    void set_volume_rolloff(float rolloff) override;
    void set_distance(float mind, float maxd) override;
    void set_source_relative(bool relative) override;
    auto is_source_relative() const -> bool override;

    void set_playback_position(float seconds) override;
    auto get_playback_position() const -> float override;
    auto get_playback_duration() const -> float override;

    void play() override;
    void stop() override;
    void pause() override;
    auto is_playing() const -> bool override;
    auto is_paused() const -> bool override;
    auto is_stopped() const -> bool override;

    void mute() override;
    void unmute() override;
    auto is_muted() const -> bool override;

    void update_stream() override;
    void set_direct_filter(const filter_settings& filter) override;

protected:
    void apply_effect_send(std::size_t index, detail::effect_impl* effect, const effect_send& send) override;

private:
    /// The same four states OpenAL gives a source.
    enum class play_state
    {
        initial,
        playing,
        paused,
        stopped
    };

    /// One sound being read from the start: its own cursor over the shared samples, ma_sound for
    /// resampling and looping, and the node that pans and sends it.
    struct voice
    {
        ma_audio_buffer_ref data{};
        ma_sound sound{};
        std::unique_ptr<voice_node> node;
        bool is_data_ready{false};
        bool is_sound_ready{false};
        /// False until it first plays: until then starting it is starting from the top.
        bool has_started{false};

        ~voice();
    };

    auto create_voice() -> bool;
    void destroy_voice();
    void attach_send(std::size_t index);
    /// Runs the voice when the source is playing with a pitch that moves it.
    void apply_run_state();
    /// A voice that reached its end stops the source.
    void refresh_state() const;
    void apply_position(float seconds);
    void apply_effective_volume();

    device_impl& device_;
    shared_source shared_{};
    std::array<shared_send, max_effect_sends> shared_sends_{};
    std::unique_ptr<voice> voice_;

    /// non owning
    sound_impl* bound_sound_{nullptr};

    float volume_{1.0f};
    bool is_muted_{false};
    bool is_looping_{false};

    /// Seconds to start from when the voice for it does not exist yet.
    float pending_position_{0.0f};
    mutable play_state state_{play_state::initial};
};
} // namespace miniaudio
} // namespace detail
} // namespace audio
