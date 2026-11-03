#pragma once

#include "../effect.h"
#include "../sound_info.h"
#include "../types.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace audio
{
namespace detail
{
class effect_impl;
class sound_impl;

/// How many effects one source can send to at once.
constexpr std::size_t max_effect_sends = 3;

//-----------------------------------------------------------------------------
/// What a backend does for audio::source. The base remembers the source's effect
/// sends, so each backend only applies them; its destructor calls remove_all_effects.
//-----------------------------------------------------------------------------
class source_impl
{
public:
    virtual ~source_impl() = default;

    source_impl() = default;
    source_impl(const source_impl& rhs) = delete;
    source_impl& operator=(const source_impl& rhs) = delete;

    virtual auto is_valid() const -> bool = 0;

    virtual auto bind(sound_impl& sound) -> bool = 0;
    virtual void unbind() = 0;
    virtual auto has_bound_sound() const -> bool = 0;
    virtual auto get_bound_sound_uid() const -> uintptr_t = 0;
    virtual auto get_bound_sound_info() const -> const sound_info& = 0;

    virtual void set_loop(bool on) = 0;
    virtual auto is_looping() const -> bool = 0;
    virtual void set_volume(float volume) = 0;
    virtual auto get_volume() const -> float = 0;
    virtual void set_pitch(float pitch) = 0;
    virtual auto get_pitch() const -> float = 0;
    virtual void set_position(const float3& position) = 0;
    virtual void set_velocity(const float3& velocity) = 0;
    virtual void set_orientation(const float3& direction, const float3& up) = 0;
    virtual void set_volume_rolloff(float rolloff) = 0;
    virtual void set_distance(float mind, float maxd) = 0;
    virtual void set_source_relative(bool relative) = 0;
    virtual auto is_source_relative() const -> bool = 0;

    virtual void set_playback_position(float seconds) = 0;
    virtual auto get_playback_position() const -> float = 0;
    virtual auto get_playback_duration() const -> float = 0;

    virtual void play() = 0;
    virtual void stop() = 0;
    virtual void pause() = 0;
    virtual auto is_playing() const -> bool = 0;
    virtual auto is_paused() const -> bool = 0;
    virtual auto is_stopped() const -> bool = 0;

    virtual void mute() = 0;
    virtual void unmute() = 0;
    virtual auto is_muted() const -> bool = 0;

    virtual void update_stream() = 0;
    virtual void set_direct_filter(const filter_settings& filter) = 0;

    /// Adds a send, or changes it when this effect already has one. False when no send is free.
    auto add_effect(effect_impl& effect, const effect_send& send) -> bool;
    void remove_effect(effect_impl& effect);
    auto has_effect(const effect_impl& effect) const -> bool;

protected:
    /// Applies a send: a null effect ends it. Only the base calls this.
    virtual void apply_effect_send(std::size_t index, effect_impl* effect, const effect_send& send) = 0;

    /// Ends every send. A backend calls it first in its destructor.
    void remove_all_effects();

    auto get_effect_send(std::size_t index) const -> effect_impl*
    {
        return sends_[index].effect;
    }

    auto get_effect_send_settings(std::size_t index) const -> const effect_send&
    {
        return sends_[index].settings;
    }

private:
    friend class effect_impl;

    struct send_slot
    {
        /// non owning
        effect_impl* effect{};
        effect_send settings{};
    };

    void clear_send(std::size_t index);

    std::array<send_slot, max_effect_sends> sends_{};
};
} // namespace detail
} // namespace audio
