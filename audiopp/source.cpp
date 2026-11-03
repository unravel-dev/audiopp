#include "source.h"
#include "impl/device_impl.h"
#include "impl/source_impl.h"

namespace audio
{
source::source()
    : impl_(detail::get_active_device().create_source())
{
}

source::~source() = default;

source::source(source&& rhs) noexcept = default;

source& source::operator=(source&& rhs) noexcept = default;

void source::play()
{
    if(is_valid())
    {
        impl_->play();
    }
}

void source::stop()
{
    if(is_valid())
    {
        impl_->stop();
    }
}

void source::force_stop()
{
    stop();
}

void source::pause()
{
    if(is_valid())
    {
        impl_->pause();
    }
}

void source::resume()
{
    play();
}

void source::mute()
{
    if(is_valid())
    {
        impl_->mute();
    }
}

void source::unmute()
{
    if(is_valid())
    {
        impl_->unmute();
    }
}

auto source::is_muted() const -> bool
{
    if(is_valid())
    {
        return impl_->is_muted();
    }
    return false;
}

auto source::is_playing() const -> bool
{
    if(is_valid())
    {
        return impl_->is_playing();
    }
    return false;
}

auto source::is_paused() const -> bool
{
    if(is_valid())
    {
        return impl_->is_paused();
    }
    return false;
}

auto source::is_stopped() const -> bool
{
    if(is_valid())
    {
        return impl_->is_stopped();
    }
    return true;
}

auto source::is_looping() const -> bool
{
    if(is_valid())
    {
        return impl_->is_looping();
    }
    return false;
}

void source::set_loop(bool on)
{
    if(is_valid())
    {
        impl_->set_loop(on);
    }
}

void source::set_volume(float volume) const
{
    if(is_valid())
    {
        impl_->set_volume(volume);
    }
}

/* pitch, speed stretching */
void source::set_pitch(float pitch) const
{
    // if pitch == 0.f pitch = 0.0001f;
    if(is_valid())
    {
        impl_->set_pitch(pitch);
    }
}

void source::set_position(const float3& position) const
{
    if(is_valid())
    {
        impl_->set_position(position);
    }
}

void source::set_velocity(const float3& velocity) const
{
    if(is_valid())
    {
        impl_->set_velocity(velocity);
    }
}

void source::set_orientation(const float3& direction, const float3& up) const
{
    if(is_valid())
    {
        impl_->set_orientation(direction, up);
    }
}

void source::set_volume_rolloff(float rolloff) const
{
    if(is_valid())
    {
        impl_->set_volume_rolloff(rolloff);
    }
}

void source::set_source_relative(bool relative) const
{
    if(is_valid())
    {
        impl_->set_source_relative(relative);
    }
}

auto source::is_source_relative() const -> bool
{
    return is_valid() ? impl_->is_source_relative() : false;
}

void source::set_distance(float mind, float maxd) const
{
    if(is_valid())
    {
        impl_->set_distance(mind, maxd);
    }
}

void source::set_playback_position(duration_t offset)
{
    if(is_valid())
    {
        impl_->set_playback_position(float(offset.count()));
    }
}

auto source::get_playback_position() const -> duration_t
{
    if(is_valid())
    {
        return duration_t(impl_->get_playback_position());
    }
    return duration_t::zero();
}

auto source::get_playback_duration() const -> duration_t
{
    if(is_valid())
    {
        return duration_t(impl_->get_playback_duration());
    }
    return duration_t::zero();
}

auto source::get_volume() const -> float
{
    return is_valid() ? impl_->get_volume() : 0.f;
}

auto source::get_pitch() const -> float
{
    return is_valid() ? impl_->get_pitch() : 0.f;
}

auto source::is_valid() const -> bool
{
    return impl_ && impl_->is_valid();
}

auto source::add_effect(effect& e, const effect_send& send) -> bool
{
    return is_valid() && e.impl_ && impl_->add_effect(*e.impl_, send);
}

void source::remove_effect(effect& e)
{
    if(is_valid() && e.impl_)
    {
        impl_->remove_effect(*e.impl_);
    }
}

auto source::has_effect(const effect& e) const -> bool
{
    return is_valid() && e.impl_ && impl_->has_effect(*e.impl_);
}

void source::set_direct_filter(const filter_settings& filter)
{
    if(is_valid())
    {
        impl_->set_direct_filter(filter);
    }
}

void source::update(duration_t /*dt*/)
{
    if(is_valid())
    {
        impl_->update_stream();
    }
}

auto source::get_bound_sound_uid() const -> uintptr_t
{
    return impl_ ? impl_->get_bound_sound_uid() : 0;
}

auto source::get_uid() const -> uintptr_t
{
    return reinterpret_cast<uintptr_t>(impl_.get());
}

auto source::get_bound_sound_info() const -> const sound_info&
{
    static const sound_info empty{};
    return is_valid() ? impl_->get_bound_sound_info() : empty;
}

void source::bind(const sound& snd)
{
    if(is_valid() && snd.impl_)
    {
        impl_->bind(*snd.impl_);
    }
}

void source::unbind()
{
    if(is_valid())
    {
        impl_->unbind();
    }
}

auto source::has_bound_sound() const -> bool
{
    if(is_valid())
    {
        return impl_->has_bound_sound();
    }

    return false;
}

} // namespace audio
