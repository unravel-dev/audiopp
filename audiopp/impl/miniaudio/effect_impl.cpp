#include "effect_impl.h"

#include "../../exception.h"
#include "../thread_check.h"
#include "device_impl.h"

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
/// One block's worth of the stereo a processor makes, which longer requests repeat.
constexpr std::uint32_t chunk_frames = 256;

/// Output quieter than this, for this long with no input coming, means the tail has died: the
/// processor stops running until sound arrives, so an idle effect costs nothing.
constexpr float silence_threshold = 1e-5f;
constexpr std::uint32_t silence_seconds = 1;

/// Rear speakers share a stereo channel with the front ones at this level, to keep the power.
constexpr float surround_scale = 0.70710678f;

/// How much of the left and the right a channel plays, for each layout above stereo.
struct channel_mix
{
    float left;
    float right;
};

auto get_channel_mix(std::uint32_t channels, std::uint32_t channel) -> channel_mix
{
    constexpr channel_mix l{surround_scale, 0.0f};
    constexpr channel_mix r{0.0f, surround_scale};
    constexpr channel_mix c{0.5f, 0.5f};
    constexpr channel_mix none{0.0f, 0.0f};
    if(channels == 1)
    {
        return c;
    }
    if(channels == 2)
    {
        return channel == 0 ? channel_mix{1.0f, 0.0f} : channel_mix{0.0f, 1.0f};
    }
    static const channel_mix layout_3[] = {{1.0f, 0.0f}, {0.0f, 1.0f}, none};
    static const channel_mix layout_4[] = {l, r, l, r};
    static const channel_mix layout_5[] = {l, r, none, l, r};
    static const channel_mix layout_6[] = {l, r, none, none, l, r};
    static const channel_mix layout_7[] = {l, r, none, none, c, l, r};
    static const channel_mix layout_8[] = {l, r, none, none, l, r, l, r};
    switch(channels)
    {
        case 3:
            return layout_3[channel];
        case 4:
            return layout_4[channel];
        case 5:
            return layout_5[channel];
        case 6:
            return layout_6[channel];
        case 7:
            return layout_7[channel];
        default:
            return layout_8[channel];
    }
}

const ma_node_vtable* get_vtable(void (*process)(ma_node*, const float**, ma_uint32*, float**, ma_uint32*))
{
    static const ma_node_vtable vtable{process, nullptr, 1, 1, MA_NODE_FLAG_CONTINUOUS_PROCESSING | MA_NODE_FLAG_ALLOW_NULL_INPUT};
    return &vtable;
}
} // namespace

effect_impl::effect_impl(device_impl& device)
    : sample_rate_(float(device.get_sample_rate()))
    , channels_(device.get_channels())
{
    check_context_thread();
    node_.owner = this;
    auto& engine = device.get_engine();
    const ma_uint32 input_channels[1] = {1};
    const ma_uint32 output_channels[1] = {channels_};
    auto config = ma_node_config_init();
    config.vtable = get_vtable(&effect_impl::on_process);
    config.pInputChannels = input_channels;
    config.pOutputChannels = output_channels;
    if(ma_node_init(ma_engine_get_node_graph(&engine), &config, nullptr, &node_.base) != MA_SUCCESS)
    {
        throw audio::exception("Cannot create an audio effect.");
    }
    is_node_ready_ = true;
    ma_node_attach_output_bus(&node_.base, 0, ma_engine_get_endpoint(&engine), 0);
}

effect_impl::~effect_impl()
{
    detach_from_all_sources();
    if(is_node_ready_)
    {
        // Waits for the audio thread to leave the node, so from here on the processors are ours alone.
        ma_node_uninit(&node_.base, nullptr);
    }
    delete_retired();
    delete pending_.exchange(nullptr);
    delete active_;
}

void effect_impl::install(std::unique_ptr<effect_processor> processor)
{
    delete_retired();
    latest_ = processor.get();
    // A processor the audio thread never picked up goes straight away.
    delete pending_.exchange(processor.release());
}

void effect_impl::delete_retired()
{
    auto* processor = retired_.exchange(nullptr);
    while(processor != nullptr)
    {
        auto* next = processor->next_retired;
        delete processor;
        processor = next;
    }
}

template <typename Processor, typename Settings>
void effect_impl::apply_settings(effect_type type, const Settings& settings)
{
    check_context_thread();
    if(get_type() == type)
    {
        static_cast<Processor*>(latest_)->set(settings);
        return;
    }
    auto processor = std::make_unique<Processor>(sample_rate_);
    processor->set(settings);
    install(std::move(processor));
    set_type(type);
}

void effect_impl::set(const reverb_settings& settings)
{
    apply_settings<reverb_processor>(effect_type::reverb, settings);
}

void effect_impl::set(const echo_settings& settings)
{
    apply_settings<echo_processor>(effect_type::echo, settings);
}

void effect_impl::set(const chorus_settings& settings)
{
    apply_settings<chorus_processor>(effect_type::chorus, settings);
}

void effect_impl::set(const flanger_settings& settings)
{
    apply_settings<flanger_processor>(effect_type::flanger, settings);
}

void effect_impl::set(const distortion_settings& settings)
{
    apply_settings<distortion_processor>(effect_type::distortion, settings);
}

void effect_impl::set(const ring_modulator_settings& settings)
{
    apply_settings<ring_modulator_processor>(effect_type::ring_modulator, settings);
}

void effect_impl::set(const equalizer_settings& settings)
{
    apply_settings<equalizer_processor>(effect_type::equalizer, settings);
}

void effect_impl::set_gain(float gain)
{
    check_context_thread();
    gain_.store(gain, std::memory_order_relaxed);
}

auto effect_impl::get_gain() const -> float
{
    return gain_.load(std::memory_order_relaxed);
}

auto effect_impl::is_valid() const -> bool
{
    return is_node_ready_;
}

auto effect_impl::get_input_node() -> ma_node*
{
    return &node_.base;
}

void effect_impl::on_process(ma_node* node, const float** frames_in, ma_uint32* frame_count_in, float** frames_out, ma_uint32* frame_count_out)
{
    auto* self = reinterpret_cast<node_data*>(node)->owner;
    const std::uint32_t frames = *frame_count_out;
    // A null input means nothing is sending: the tail plays on with silence going in.
    self->process(frames_in != nullptr ? frames_in[0] : nullptr, frames_out[0], frames);
    *frame_count_in = frames;
}

void effect_impl::take_pending_processor()
{
    auto* pending = pending_.exchange(nullptr);
    if(pending != nullptr)
    {
        retire(active_);
        active_ = pending;
        silent_frames_ = 0;
    }
}

void effect_impl::retire(effect_processor* processor)
{
    if(processor == nullptr)
    {
        return;
    }
    processor->next_retired = retired_.load(std::memory_order_relaxed);
    while(!retired_.compare_exchange_weak(processor->next_retired, processor))
    {
    }
}

void effect_impl::process(const float* input, float* output, std::uint32_t frames)
{
    take_pending_processor();
    const auto silence_limit = silence_seconds * std::uint32_t(sample_rate_);
    const bool is_idle = input == nullptr && silent_frames_ >= silence_limit;
    if(active_ == nullptr || is_idle)
    {
        std::fill_n(output, frames * channels_, 0.0f);
        return;
    }

    float silence[chunk_frames] = {};
    float left[chunk_frames];
    float right[chunk_frames];
    const float target_gain = gain_.load(std::memory_order_relaxed);
    const float gain_step = frames > 0 ? (target_gain - applied_gain_) / float(frames) : 0.0f;
    float gain = applied_gain_;
    float loudest = 0.0f;

    std::uint32_t done = 0;
    while(done < frames)
    {
        const auto count = std::min(frames - done, chunk_frames);
        active_->process(input != nullptr ? input + done : silence, left, right, count);
        for(std::uint32_t frame = 0; frame < count; ++frame)
        {
            gain += gain_step;
            loudest = std::max(loudest, std::max(std::fabs(left[frame]), std::fabs(right[frame])));
            for(std::uint32_t channel = 0; channel < channels_; ++channel)
            {
                const auto mix = get_channel_mix(channels_, channel);
                output[(done + frame) * channels_ + channel] = (left[frame] * mix.left + right[frame] * mix.right) * gain;
            }
        }
        done += count;
    }
    applied_gain_ = target_gain;

    if(input != nullptr || loudest > silence_threshold)
    {
        silent_frames_ = 0;
    }
    else
    {
        silent_frames_ = std::min(silent_frames_ + frames, silence_limit);
    }
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
