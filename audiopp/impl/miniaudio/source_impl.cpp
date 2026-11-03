#include "source_impl.h"

#include "../../exception.h"
#include "../../logger.h"
#include "../sound_impl.h"
#include "../thread_check.h"
#include "device_impl.h"
#include "effect_impl.h"

#include <algorithm>

namespace audio
{
namespace detail
{
namespace miniaudio
{

namespace
{
auto get_format(const sound_info& info) -> ma_format
{
    switch(info.bits_per_sample)
    {
        case 8:
            return ma_format_u8;
        case 16:
            return ma_format_s16;
        default:
            error() << "Unsupported bits per sample count : " << uint32_t(info.bits_per_sample);
            return ma_format_unknown;
    }
}

auto is_supported(const sound_info& info) -> bool
{
    if(info.channels != 1 && info.channels != 2)
    {
        error() << "Unsupported channel count : " << uint32_t(info.channels);
        return false;
    }
    return get_format(info) != ma_format_unknown;
}
} // namespace

source_impl::voice::~voice()
{
    // The sound first: it reads from data and plays into node, and detaching it waits for the audio thread.
    if(is_sound_ready)
    {
        ma_sound_uninit(&sound);
    }
    node.reset();
    if(is_data_ready)
    {
        ma_audio_buffer_ref_uninit(&data);
    }
}

source_impl::source_impl(device_impl& device)
    : device_(device)
{
}

source_impl::~source_impl()
{
    remove_all_effects();
    unbind();
}

auto source_impl::is_valid() const -> bool
{
    return true;
}

auto source_impl::create_voice() -> bool
{
    if(bound_sound_ == nullptr)
    {
        return false;
    }
    const auto& info = bound_sound_->get_info();
    if(!is_supported(info))
    {
        return false;
    }

    auto created = std::make_unique<voice>();
    const auto format = get_format(info);
    const auto frames = bound_sound_->get_samples().size() / ma_get_bytes_per_frame(format, info.channels);
    if(ma_audio_buffer_ref_init(format, info.channels, bound_sound_->get_samples().data(), frames, &created->data) != MA_SUCCESS)
    {
        return false;
    }
    created->is_data_ready = true;
    // miniaudio takes the rate from this field, which its init leaves for the caller.
    created->data.sampleRate = info.sample_rate;

    auto& engine = device_.get_engine();
    created->node = std::make_unique<voice_node>(engine, created->sound, info.channels, info.sample_rate, shared_, device_.get_shared_listener(), shared_sends_);
    if(!created->node->is_valid())
    {
        return false;
    }

    auto config = ma_sound_config_init_2(&engine);
    config.pDataSource = &created->data;
    config.pInitialAttachment = created->node->get_node();
    config.channelsOut = MA_SOUND_SOURCE_CHANNEL_COUNT;
    config.flags = MA_SOUND_FLAG_NO_SPATIALIZATION;
    if(ma_sound_init_ex(&engine, &config, &created->sound) != MA_SUCCESS)
    {
        return false;
    }
    created->is_sound_ready = true;
    ma_sound_set_looping(&created->sound, is_looping_ ? MA_TRUE : MA_FALSE);
    created->node->apply_pitch(shared_.pitch.load(std::memory_order_relaxed));

    voice_ = std::move(created);
    for(std::size_t i = 0; i < max_effect_sends; ++i)
    {
        attach_send(i);
    }
    return true;
}

void source_impl::destroy_voice()
{
    voice_.reset();
}

void source_impl::attach_send(std::size_t index)
{
    if(!voice_)
    {
        return;
    }
    const auto bus = voice_node::get_send_bus(index);
    auto* effect = get_effect_send(index);
    if(effect == nullptr)
    {
        ma_node_detach_output_bus(voice_->node->get_node(), bus);
        return;
    }
    ma_node_attach_output_bus(voice_->node->get_node(), bus, static_cast<effect_impl*>(effect)->get_input_node(), 0);
}

auto source_impl::bind(sound_impl& sound) -> bool
{
    unbind();
    bound_sound_ = &sound;
    bound_sound_->add_source(this);
    state_ = play_state::initial;
    pending_position_ = 0.0f;
    return create_voice();
}

void source_impl::unbind()
{
    destroy_voice();
    if(bound_sound_ != nullptr)
    {
        bound_sound_->remove_source(this);
        bound_sound_ = nullptr;
        state_ = play_state::initial;
    }
    pending_position_ = 0.0f;
}

auto source_impl::has_bound_sound() const -> bool
{
    return bound_sound_ != nullptr;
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

void source_impl::set_loop(bool on)
{
    check_context_thread();
    is_looping_ = on;
    if(voice_)
    {
        ma_sound_set_looping(&voice_->sound, on ? MA_TRUE : MA_FALSE);
    }
}

auto source_impl::is_looping() const -> bool
{
    return is_looping_;
}

void source_impl::apply_effective_volume()
{
    shared_.volume.store(is_muted_ ? 0.0f : volume_, std::memory_order_relaxed);
}

void source_impl::set_volume(float volume)
{
    check_context_thread();
    volume_ = std::max(volume, 0.0f);
    apply_effective_volume();
}

auto source_impl::get_volume() const -> float
{
    return volume_;
}

void source_impl::set_pitch(float pitch)
{
    check_context_thread();
    if(pitch < 0.0f)
    {
        return;
    }
    shared_.pitch.store(pitch, std::memory_order_relaxed);
    apply_run_state();
}

auto source_impl::get_pitch() const -> float
{
    return shared_.pitch.load(std::memory_order_relaxed);
}

void source_impl::set_position(const float3& position)
{
    check_context_thread();
    shared_.position.store(position);
}

void source_impl::set_velocity(const float3& velocity)
{
    check_context_thread();
    shared_.velocity.store(velocity);
}

void source_impl::set_orientation(const float3& /*direction*/, const float3& /*up*/)
{
    // An orientation only matters to sound cones, which this library does not offer.
    check_context_thread();
}

void source_impl::set_volume_rolloff(float rolloff)
{
    check_context_thread();
    shared_.rolloff.store(rolloff, std::memory_order_relaxed);
}

void source_impl::set_distance(float mind, float maxd)
{
    check_context_thread();
    shared_.min_distance.store(mind, std::memory_order_relaxed);
    shared_.max_distance.store(maxd, std::memory_order_relaxed);
}

void source_impl::set_source_relative(bool relative)
{
    check_context_thread();
    shared_.is_relative.store(relative, std::memory_order_relaxed);
}

auto source_impl::is_source_relative() const -> bool
{
    return shared_.is_relative.load(std::memory_order_relaxed);
}

void source_impl::apply_position(float seconds)
{
    const auto frame = ma_uint64(std::max(seconds, 0.0f) * float(bound_sound_->get_info().sample_rate));
    ma_sound_seek_to_pcm_frame(&voice_->sound, frame);
}

void source_impl::set_playback_position(float seconds)
{
    check_context_thread();
    refresh_state();
    if(voice_ && !voice_->has_started)
    {
        pending_position_ = 0.0f;
        apply_position(seconds);
        return;
    }
    if(voice_ && (state_ == play_state::playing || state_ == play_state::paused))
    {
        apply_position(seconds);
        return;
    }
    pending_position_ = seconds;
}

auto source_impl::get_playback_position() const -> float
{
    refresh_state();
    // Only a running sound has a position: a seek made before it plays shows once it does.
    if((state_ != play_state::playing && state_ != play_state::paused) || !voice_)
    {
        return 0.0f;
    }
    float seconds = 0.0f;
    ma_sound_get_cursor_in_seconds(&voice_->sound, &seconds);
    return seconds;
}

auto source_impl::get_playback_duration() const -> float
{
    return bound_sound_ != nullptr ? float(bound_sound_->get_info().duration.count()) : 0.0f;
}

void source_impl::play()
{
    check_context_thread();
    refresh_state();
    if(bound_sound_ == nullptr)
    {
        state_ = play_state::stopped;
        return;
    }
    const bool is_resuming = state_ == play_state::paused;
    if(!is_resuming && (!voice_ || voice_->has_started))
    {
        // Starting over: a used voice still holds samples from where it was.
        const float position = pending_position_;
        destroy_voice();
        if(!create_voice())
        {
            state_ = play_state::stopped;
            return;
        }
        if(position > 0.0f)
        {
            apply_position(position);
        }
    }
    pending_position_ = 0.0f;
    state_ = play_state::playing;
    apply_run_state();
}

void source_impl::apply_run_state()
{
    if(!voice_)
    {
        return;
    }
    const bool should_run = state_ == play_state::playing && shared_.pitch.load(std::memory_order_relaxed) > 0.0f;
    if(should_run)
    {
        voice_->has_started = true;
        ma_sound_start(&voice_->sound);
    }
    else
    {
        ma_sound_stop(&voice_->sound);
    }
}

void source_impl::stop()
{
    check_context_thread();
    set_loop(false);
    refresh_state();
    pending_position_ = 0.0f;
    if(state_ == play_state::initial && bound_sound_ == nullptr)
    {
        state_ = play_state::stopped;
        return;
    }
    state_ = play_state::stopped;
    if(voice_)
    {
        ma_sound_stop(&voice_->sound);
    }
}

void source_impl::pause()
{
    check_context_thread();
    refresh_state();
    if(state_ == play_state::playing)
    {
        state_ = play_state::paused;
        apply_run_state();
    }
}

void source_impl::refresh_state() const
{
    if(state_ == play_state::playing && voice_ && ma_sound_at_end(&voice_->sound) != MA_FALSE)
    {
        state_ = play_state::stopped;
    }
}

auto source_impl::is_playing() const -> bool
{
    refresh_state();
    return state_ == play_state::playing;
}

auto source_impl::is_paused() const -> bool
{
    refresh_state();
    return state_ == play_state::paused;
}

auto source_impl::is_stopped() const -> bool
{
    refresh_state();
    return state_ == play_state::stopped;
}

void source_impl::mute()
{
    check_context_thread();
    is_muted_ = true;
    apply_effective_volume();
}

void source_impl::unmute()
{
    check_context_thread();
    is_muted_ = false;
    apply_effective_volume();
}

auto source_impl::is_muted() const -> bool
{
    return is_muted_;
}

void source_impl::update_stream()
{
    // The samples stay in memory and the voice reads them directly: there is nothing to upload.
}

void source_impl::set_direct_filter(const filter_settings& filter)
{
    check_context_thread();
    shared_.direct_filter.gain.store(filter.gain, std::memory_order_relaxed);
    shared_.direct_filter.gain_low.store(filter.gain_low, std::memory_order_relaxed);
    shared_.direct_filter.gain_high.store(filter.gain_high, std::memory_order_relaxed);
}

void source_impl::apply_effect_send(std::size_t index, detail::effect_impl* effect, const effect_send& send)
{
    check_context_thread();
    auto& shared_send = shared_sends_[index];
    shared_send.is_attached.store(effect != nullptr, std::memory_order_relaxed);
    shared_send.gain.store(effect != nullptr ? send.gain : 0.0f, std::memory_order_relaxed);
    shared_send.filter.gain.store(send.filter.gain, std::memory_order_relaxed);
    shared_send.filter.gain_low.store(send.filter.gain_low, std::memory_order_relaxed);
    shared_send.filter.gain_high.store(send.filter.gain_high, std::memory_order_relaxed);
    attach_send(index);
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
