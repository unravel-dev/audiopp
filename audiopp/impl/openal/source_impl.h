#pragma once

#include "../source_impl.h"

#include <al.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace audio
{
namespace detail
{
namespace openal
{
class source_impl final : public detail::source_impl
{
public:
    using native_handle_type = ALuint;
    source_impl();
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

    void enqueue_buffers(const native_handle_type* handles, std::size_t count) const;

protected:
    void apply_effect_send(std::size_t index, detail::effect_impl* effect, const effect_send& send) override;

private:
    void unqueue_buffers() const;
    auto get_queued_buffers() const -> std::size_t;

    /// non owning
    sound_impl* bound_sound_ = nullptr;

    native_handle_type handle_ = 0;
    /// The filter object of the direct path, created when a source first needs it.
    ALuint direct_filter_ = 0;
    /// The filter object of each send, created when a send first needs it.
    std::array<ALuint, max_effect_sends> send_filters_{};
    float muted_volume_{1.0f};
    bool muted_{};
};
} // namespace openal
} // namespace detail
} // namespace audio
