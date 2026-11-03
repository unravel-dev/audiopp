#include "source_impl.h"

#include "../../exception.h"
#include "check.h"
#include "frame.h"
#include "effect_impl.h"
#include "efx_functions.h"
#include "sound_buffers.h"

#include <algorithm>
#include <string>

namespace audio
{
namespace detail
{
namespace openal
{
namespace
{
int count = 0;

/// The highest AL_ROOM_ROLLOFF_FACTOR a source takes.
constexpr float MAX_SEND_ROLLOFF = 1.0f;

auto is_pass_through(const filter_settings& filter) -> bool
{
    return filter.gain >= 1.0f && filter.gain_low >= 1.0f && filter.gain_high >= 1.0f;
}

/// Writes the settings into a filter object, creating it the first time.
void write_filter(ALuint& filter_id, const filter_settings& filter)
{
    const auto& efx = get_efx_functions();
    if(filter_id == 0)
    {
        al_check(efx.alGenFilters(1, &filter_id));
    }
    al_check(efx.alFilteri(filter_id, AL_FILTER_TYPE, AL_FILTER_BANDPASS));
    al_check(efx.alFilterf(filter_id, AL_BANDPASS_GAIN, filter.gain));
    al_check(efx.alFilterf(filter_id, AL_BANDPASS_GAINLF, filter.gain_low));
    al_check(efx.alFilterf(filter_id, AL_BANDPASS_GAINHF, filter.gain_high));
}
} // namespace

source_impl::source_impl()
{
    al_check(alGenSources(1, &handle_));

    if(!is_valid())
    {
        throw audio::exception("Cannot create source. Max Sources reached " + std::to_string(count));
    }

    al_check(alSourcei(handle_, AL_SOURCE_RELATIVE, AL_FALSE));

    count++;
}

source_impl::~source_impl()
{
    if(!is_valid())
    {
        return;
    }

    remove_all_effects();
    unbind();

    al_check(alDeleteSources(1, &handle_));
    count--;

    const auto& efx = get_efx_functions();
    if(direct_filter_ != 0)
    {
        al_check(efx.alDeleteFilters(1, &direct_filter_));
    }
    for(auto& filter : send_filters_)
    {
        if(filter != 0)
        {
            al_check(efx.alDeleteFilters(1, &filter));
        }
    }
}

auto source_impl::bind(sound_impl& sound) -> bool
{
    unbind();

    bound_sound_ = &sound;
    bound_sound_->add_source(this);

    // if we already have some created handles
    // then just queue them, otherwise update the stream
    auto& buffers = sound_buffers::get(sound);
    const auto& handles = buffers.native_handles();
    if(!handles.empty())
    {
        enqueue_buffers(handles.data(), handles.size());
    }
    else
    {
        update_stream();
    }

    return true;
}

auto source_impl::has_bound_sound() const -> bool
{
    return get_bound_sound_uid() != 0;
}

void source_impl::unbind()
{
    auto queued_buffers = get_queued_buffers();

    if(queued_buffers != 0)
    {
        stop();
        unqueue_buffers();
    }

    if(bound_sound_ != nullptr)
    {
        bound_sound_->remove_source(this);
        bound_sound_ = nullptr;
    }
}

void source_impl::set_playback_position(float seconds)
{
    if(bound_sound_ != nullptr)
    {
        auto& buffers = sound_buffers::get(*bound_sound_);
        auto duration = duration_t(seconds);
        auto extra_duration = duration_t(1.0f);
        auto required_size = buffers.get_byte_size_for(duration + extra_duration);
        buffers.upload_until(required_size);
    }

    al_check(alSourcef(handle_, AL_SEC_OFFSET, seconds));
}

auto source_impl::get_volume() const -> float
{
    if(muted_)
    {
        return muted_volume_;
    }

    ALfloat gain = 0.f;
    al_check(alGetSourcef(handle_, AL_GAIN, &gain));
    return gain;
}

auto source_impl::get_pitch() const -> float
{
    ALfloat pitch = 0.f;
    al_check(alGetSourcef(handle_, AL_PITCH, &pitch));
    return pitch;
}

auto source_impl::get_playback_position() const -> float
{
    ALfloat seconds = 0.0f;
    al_check(alGetSourcef(handle_, AL_SEC_OFFSET, &seconds));
    return static_cast<float>(seconds);
}

auto source_impl::get_playback_duration() const -> float
{
    if(bound_sound_ != nullptr)
    {
        return float(bound_sound_->get_info().duration.count());
    }
    return 0.0f;
}

void source_impl::play()
{
    al_check(alSourcePlay(handle_));
}

void source_impl::stop()
{
    set_loop(false);
    al_check(alSourceStop(handle_));
}

void source_impl::pause()
{
    al_check(alSourcePause(handle_));
}

auto source_impl::is_playing() const -> bool
{
    ALint state = AL_INITIAL;
    al_check(alGetSourcei(handle_, AL_SOURCE_STATE, &state));
    return (state == AL_PLAYING);
}

auto source_impl::is_paused() const -> bool
{
    ALint state = AL_INITIAL;
    al_check(alGetSourcei(handle_, AL_SOURCE_STATE, &state));
    return (state == AL_PAUSED);
}

auto source_impl::is_stopped() const -> bool
{
    ALint state = AL_INITIAL;
    al_check(alGetSourcei(handle_, AL_SOURCE_STATE, &state));
    return (state == AL_STOPPED);
}

void source_impl::mute()
{
    if(is_muted())
    {
        return;
    }
    muted_volume_ = get_volume();
    set_volume(0.0f);
    muted_ = true;
}

void source_impl::unmute()
{
    if(!is_muted())
    {
        return;
    }
    muted_ = false;
    set_volume(muted_volume_);
}

auto source_impl::is_muted() const -> bool
{
    return muted_;
}

void source_impl::set_loop(bool on)
{
    al_check(alSourcei(handle_, AL_LOOPING, on ? AL_TRUE : AL_FALSE));
}

void source_impl::set_volume(float volume)
{
    if(muted_)
    {
        muted_volume_ = volume;
    }
    else
    {
        al_check(alSourcef(handle_, AL_GAIN, volume));
    }
}

/* pitch, speed stretching */
void source_impl::set_pitch(float pitch)
{
    // if pitch == 0.f pitch = 0.0001f;
    al_check(alSourcef(handle_, AL_PITCH, pitch));
}

void source_impl::set_position(const float3& position)
{
    const float3 mirrored = to_openal_frame(position);
    al_check(alSourcefv(handle_, AL_POSITION, mirrored.data()));
}

void source_impl::set_velocity(const float3& velocity)
{
    const float3 mirrored = to_openal_frame(velocity);
    al_check(alSourcefv(handle_, AL_VELOCITY, mirrored.data()));
}

void source_impl::set_orientation(const float3& direction, const float3& up)
{
    const float3 at = to_openal_frame(direction);
    const float3 top = to_openal_frame(up);
    float orientation6[] = {at[0], at[1], at[2], top[0], top[1], top[2]};
    al_check(alSourcefv(handle_, AL_ORIENTATION, orientation6));
}

void source_impl::set_volume_rolloff(float rolloff)
{
    al_check(alSourcef(handle_, AL_ROLLOFF_FACTOR, rolloff));
    // The sound a send carries falls with distance like the sound played directly, up to the most OpenAL takes.
    al_check(alSourcef(handle_, AL_ROOM_ROLLOFF_FACTOR, std::min(rolloff, MAX_SEND_ROLLOFF)));
}

void source_impl::set_source_relative(bool relative)
{
    al_check(alSourcei(handle_, AL_SOURCE_RELATIVE, relative ? AL_TRUE : AL_FALSE));
}

auto source_impl::is_source_relative() const -> bool
{
    ALint relative = AL_FALSE;
    al_check(alGetSourcei(handle_, AL_SOURCE_RELATIVE, &relative));
    return relative == AL_TRUE;
}

void source_impl::set_distance(float mind, float maxd)
{
    // The distance that the source will be the loudest (if the listener is
    // closer, it won't be any louder than if they were at this distance)
    al_check(alSourcef(handle_, AL_REFERENCE_DISTANCE, mind));

    // The distance that the source will be the quietest (if the listener is
    // farther, it won't be any quieter than if they were at this distance)
    al_check(alSourcef(handle_, AL_MAX_DISTANCE, maxd));
}

auto source_impl::is_valid() const -> bool
{
    return handle_ != 0;
}

auto source_impl::is_looping() const -> bool
{
    ALint loop = AL_FALSE;
    al_check(alGetSourcei(handle_, AL_LOOPING, &loop));
    return loop != 0;
}

void source_impl::update_stream()
{
    if(bound_sound_ != nullptr)
    {
        sound_buffers::get(*bound_sound_).upload_chunk();
    }
}

auto source_impl::get_bound_sound_uid() const -> uintptr_t
{
    return reinterpret_cast<uintptr_t>(bound_sound_);
}

auto source_impl::get_bound_sound_info() const -> const sound_info&
{
    if(bound_sound_ == nullptr)
    {
        static const sound_info empty{};
        return empty;
    }

    return bound_sound_->get_info();
}

void source_impl::enqueue_buffers(const native_handle_type* handles, std::size_t count) const
{
    al_check(alSourceQueueBuffers(handle_, ALsizei(count), handles));
}

void source_impl::unqueue_buffers() const
{
    al_check(alSourcei(handle_, AL_BUFFER, 0));
}

auto source_impl::get_queued_buffers() const -> std::size_t
{
    ALint queued = 0;
    al_check(alGetSourcei(handle_, AL_BUFFERS_QUEUED, &queued));
    return static_cast<std::size_t>(queued);
}

void source_impl::set_direct_filter(const filter_settings& filter)
{
    if(is_pass_through(filter))
    {
        al_check(alSourcei(handle_, AL_DIRECT_FILTER, AL_FILTER_NULL));
        return;
    }
    write_filter(direct_filter_, filter);
    al_check(alSourcei(handle_, AL_DIRECT_FILTER, ALint(direct_filter_)));
}

void source_impl::apply_effect_send(std::size_t index, detail::effect_impl* effect, const effect_send& send)
{
    if(effect == nullptr)
    {
        al_check(alSource3i(handle_, AL_AUXILIARY_SEND_FILTER, AL_EFFECTSLOT_NULL, ALint(index), AL_FILTER_NULL));
        return;
    }
    filter_settings filter = send.filter;
    filter.gain *= send.gain;
    ALint filter_id = AL_FILTER_NULL;
    if(!is_pass_through(filter))
    {
        write_filter(send_filters_[index], filter);
        filter_id = ALint(send_filters_[index]);
    }
    const auto slot = static_cast<effect_impl*>(effect)->get_slot();
    al_check(alSource3i(handle_, AL_AUXILIARY_SEND_FILTER, ALint(slot), ALint(index), filter_id));
}

} // namespace openal
} // namespace detail
} // namespace audio
