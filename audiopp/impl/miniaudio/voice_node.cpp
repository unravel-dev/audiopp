#include "voice_node.h"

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
/// The shelf slope of a filter: 1 is the steepest with no bump at the corner.
constexpr float filter_slope = 1.0f;

/// The highest rolloff the sound a send carries follows, as OpenAL's room rolloff.
constexpr float max_send_rolloff = 1.0f;

/// The denominator of a playback rate.
constexpr double rate_precision = 1000000.0;

/// One bus for the listener, then one per effect send.
constexpr std::uint32_t direct_bus = 0;
constexpr std::uint32_t output_bus_count = 1 + std::uint32_t(max_effect_sends);

const ma_node_vtable* get_vtable(void (*process)(ma_node*, const float**, ma_uint32*, float**, ma_uint32*))
{
    static const ma_node_vtable vtable{process, nullptr, 1, ma_uint8(output_bus_count), 0};
    return &vtable;
}

auto is_pass_through(const filter_settings& filter) -> bool
{
    return filter.gain_low >= 1.0f && filter.gain_high >= 1.0f;
}

/// A floor on a shelf's gain: the cookbook's shelves need a ratio above zero.
constexpr float min_shelf_gain = 0.001f;

auto read_filter(const atomic_filter& filter) -> filter_settings
{
    filter_settings settings;
    settings.gain = filter.gain.load(std::memory_order_relaxed);
    settings.gain_low = filter.gain_low.load(std::memory_order_relaxed);
    settings.gain_high = filter.gain_high.load(std::memory_order_relaxed);
    return settings;
}
} // namespace

voice_node::voice_node(ma_engine& engine,
                       ma_sound& sound,
                       std::uint32_t channels_in,
                       std::uint32_t sample_rate_in,
                       const shared_source& source,
                       const shared_listener& listener,
                       const std::array<shared_send, max_effect_sends>& sends)
    : sound_(sound)
    , channels_in_(channels_in)
    , channels_out_(ma_engine_get_channels(&engine))
    , sample_rate_(float(ma_engine_get_sample_rate(&engine)))
    , rate_ratio_(float(sample_rate_in) / sample_rate_)
    , source_(source)
    , listener_(listener)
    , sends_(sends)
{
    ma_uint32 input_channels[1] = {channels_in_};
    ma_uint32 output_channels[output_bus_count] = {};
    output_channels[direct_bus] = channels_out_;
    for(std::size_t i = 0; i < max_effect_sends; ++i)
    {
        output_channels[get_send_bus(i)] = 1;
    }

    auto config = ma_node_config_init();
    config.vtable = get_vtable(&voice_node::on_process);
    config.pInputChannels = input_channels;
    config.pOutputChannels = output_channels;
    if(ma_node_init(ma_engine_get_node_graph(&engine), &config, nullptr, &base_) != MA_SUCCESS)
    {
        return;
    }
    is_valid_ = ma_node_attach_output_bus(&base_, direct_bus, ma_engine_get_endpoint(&engine), 0) == MA_SUCCESS;
}

voice_node::~voice_node()
{
    ma_node_uninit(&base_, nullptr);
}

auto voice_node::get_node() -> ma_node*
{
    return &base_;
}

auto voice_node::get_send_bus(std::size_t index) -> std::uint32_t
{
    return std::uint32_t(index) + 1;
}

auto voice_node::is_valid() const -> bool
{
    return is_valid_;
}

void voice_node::on_process(ma_node* node, const float** frames_in, ma_uint32* frame_count_in, float** frames_out, ma_uint32* frame_count_out)
{
    // ma_node_base is the first member, so this is the object it belongs to.
    auto* self = reinterpret_cast<voice_node*>(node);
    const std::uint32_t frames = std::min(*frame_count_in, *frame_count_out);
    self->process(frames_in[0], frames_out, frames);
    *frame_count_in = frames;
    *frame_count_out = frames;
}

void voice_node::process(const float* input, float** outputs, std::uint32_t frames)
{
    update_targets();
    update_pitch();
    update_filter(direct_, channels_out_, source_.direct_filter);
    write_direct(input, outputs[direct_bus], frames);
    for(std::size_t i = 0; i < max_effect_sends; ++i)
    {
        if(sends_[i].is_attached.load(std::memory_order_relaxed))
        {
            update_filter(send_states_[i], 1, sends_[i].filter);
            write_send(input, outputs[get_send_bus(i)], i, frames);
        }
    }
    has_played_ = true;
}

void voice_node::update_targets()
{
    const float volume = source_.volume.load(std::memory_order_relaxed);
    const float direct_gain = source_.direct_filter.gain.load(std::memory_order_relaxed);
    float distance_gain = 1.0f;
    float send_distance_gain = 1.0f;

    if(channels_in_ == 1)
    {
        const float3 position = source_.position.load();
        // A position relative to the listener has z in front, and the listener's frame has it behind.
        float3 direction{{position[0], position[1], -position[2]}};
        if(!source_.is_relative.load(std::memory_order_relaxed))
        {
            const float3 offset = subtract(position, listener_.position.load());
            direction = {{dot(offset, listener_.right.load()), dot(offset, listener_.up.load()), dot(offset, listener_.back.load())}};
        }
        const float distance = std::sqrt(dot(direction, direction));
        const float rolloff = source_.rolloff.load(std::memory_order_relaxed);
        const float min_distance = source_.min_distance.load(std::memory_order_relaxed);
        const float max_distance = source_.max_distance.load(std::memory_order_relaxed);
        distance_gain = compute_distance_gain(distance, min_distance, max_distance, rolloff);
        send_distance_gain = compute_distance_gain(distance, min_distance, max_distance, std::min(rolloff, max_send_rolloff));
        if(!has_played_ || direction != panned_direction_)
        {
            compute_pan_gains(direction, channels_out_, pan_gains_.data());
            panned_direction_ = direction;
        }
    }
    else if(!has_played_)
    {
        // A sound with its own channels plays them as they are, whatever its position.
        std::fill_n(pan_gains_.begin(), channels_out_, 1.0f);
    }

    for(std::uint32_t i = 0; i < channels_out_; ++i)
    {
        direct_targets_[i] = volume * direct_gain * distance_gain * pan_gains_[i];
    }
    for(std::size_t i = 0; i < max_effect_sends; ++i)
    {
        const float send_gain = sends_[i].gain.load(std::memory_order_relaxed);
        const float filter_gain = sends_[i].filter.gain.load(std::memory_order_relaxed);
        send_targets_[i] = volume * send_distance_gain * send_gain * filter_gain;
        // A send that was not running has nothing playing to ramp from either.
        if(!has_played_ || !sends_[i].is_attached.load(std::memory_order_relaxed))
        {
            send_states_[i].gains[0] = send_targets_[i];
        }
    }

    if(!has_played_)
    {
        direct_.gains = direct_targets_;
    }
}

void voice_node::update_filter(bus_state& bus, std::uint32_t channels, const atomic_filter& filter)
{
    const filter_settings settings = read_filter(filter);
    if(settings.gain_low == bus.filter.gain_low && settings.gain_high == bus.filter.gain_high)
    {
        return;
    }
    bus.filter = settings;
    const bool was_filtered = bus.is_filtered;
    bus.is_filtered = !is_pass_through(settings);
    if(!bus.is_filtered)
    {
        return;
    }
    const float gain_low = std::max(settings.gain_low, min_shelf_gain);
    const float gain_high = std::max(settings.gain_high, min_shelf_gain);
    for(std::uint32_t i = 0; i < channels; ++i)
    {
        // The gain is what the shelf reaches at its reference frequency, so its full depth is that squared.
        bus.low_shelves[i].set_low_shelf(low_reference_hz, gain_low * gain_low, filter_slope, sample_rate_);
        bus.high_shelves[i].set_high_shelf(high_reference_hz, gain_high * gain_high, filter_slope, sample_rate_);
        if(!was_filtered)
        {
            bus.low_shelves[i].reset();
            bus.high_shelves[i].reset();
        }
    }
}

void voice_node::write_direct(const float* input, float* output, std::uint32_t frames)
{
    const float step = frames > 0 ? 1.0f / float(frames) : 0.0f;
    if(channels_in_ == 1 && channels_out_ == 2)
    {
        // The usual case by far: a mono sound panned on stereo, and most often one that holds still.
        const float left = direct_.gains[0];
        const float right = direct_.gains[1];
        const float left_delta = (direct_targets_[0] - left) * step;
        const float right_delta = (direct_targets_[1] - right) * step;
        if(left_delta == 0.0f && right_delta == 0.0f)
        {
            for(std::uint32_t frame = 0; frame < frames; ++frame)
            {
                output[frame * 2] = input[frame] * left;
                output[frame * 2 + 1] = input[frame] * right;
            }
        }
        else
        {
            for(std::uint32_t frame = 0; frame < frames; ++frame)
            {
                const float ramp = float(frame + 1);
                output[frame * 2] = input[frame] * (left + left_delta * ramp);
                output[frame * 2 + 1] = input[frame] * (right + right_delta * ramp);
            }
        }
        direct_.gains[0] = direct_targets_[0];
        direct_.gains[1] = direct_targets_[1];
    }
    else
    {
        for(std::uint32_t channel = 0; channel < channels_out_; ++channel)
        {
            const float start = direct_.gains[channel];
            const float delta = (direct_targets_[channel] - start) * step;
            // A sound with its own channels maps them one to one, and repeats them on any more outputs.
            const std::uint32_t source_channel = channels_in_ == 1 ? 0 : channel % channels_in_;
            for(std::uint32_t frame = 0; frame < frames; ++frame)
            {
                output[frame * channels_out_ + channel] = input[frame * channels_in_ + source_channel] * (start + delta * float(frame + 1));
            }
            direct_.gains[channel] = direct_targets_[channel];
        }
    }
    if(direct_.is_filtered)
    {
        for(std::uint32_t channel = 0; channel < channels_out_; ++channel)
        {
            auto& low = direct_.low_shelves[channel];
            auto& high = direct_.high_shelves[channel];
            for(std::uint32_t frame = 0; frame < frames; ++frame)
            {
                float& sample = output[frame * channels_out_ + channel];
                sample = high.process(low.process(sample));
            }
        }
    }
}

void voice_node::write_send(const float* input, float* output, std::size_t index, std::uint32_t frames)
{
    auto& state = send_states_[index];
    const float start = state.gains[0];
    const float target = send_targets_[index];
    const float delta = frames > 0 ? (target - start) / float(frames) : 0.0f;
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        // Each channel of a stereo clip sends what a mono clip sends, as on OpenAL.
        float mono = input[frame * channels_in_];
        if(channels_in_ > 1)
        {
            mono += input[frame * channels_in_ + 1];
        }
        output[frame] = mono * (start + delta * float(frame + 1));
    }
    state.gains[0] = target;
    if(state.is_filtered)
    {
        for(std::uint32_t frame = 0; frame < frames; ++frame)
        {
            output[frame] = state.high_shelves[0].process(state.low_shelves[0].process(output[frame]));
        }
    }
}

void voice_node::update_pitch()
{
    const float pitch = source_.pitch.load(std::memory_order_relaxed);
    const float3 source_velocity = source_.velocity.load();
    const float3 listener_velocity = listener_.velocity.load();
    float doppler = 1.0f;
    const bool is_moving = dot(source_velocity, source_velocity) > 0.0f || dot(listener_velocity, listener_velocity) > 0.0f;
    if(is_moving && channels_in_ == 1)
    {
        const float3 position = source_.position.load();
        const bool is_relative = source_.is_relative.load(std::memory_order_relaxed);
        const float3 to_source = is_relative ? position : subtract(position, listener_.position.load());
        // A sound relative to the listener moves with it, so only its own velocity shifts it.
        doppler = compute_doppler(to_source, is_relative ? float3{{0.0f, 0.0f, 0.0f}} : listener_velocity, source_velocity);
    }
    apply_pitch(pitch * doppler);
}

void voice_node::apply_pitch(float pitch)
{
    if(pitch == applied_pitch_ || pitch <= 0.0f)
    {
        return;
    }
    applied_pitch_ = pitch;
    // Straight to the resampler: ma_sound_set_pitch rounds the rate to a thousandth, which is a step of
    // nearly 2 cents, and this runs on the thread that reads it.
    const auto rate_in = ma_uint32(double(rate_ratio_) * double(pitch) * rate_precision + 0.5);
    ma_resampler_set_rate(&sound_.engineNode.resampler, std::max(rate_in, ma_uint32(1)), ma_uint32(rate_precision));
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
