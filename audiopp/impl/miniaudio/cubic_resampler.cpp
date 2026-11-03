#include "cubic_resampler.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <new>

namespace audio
{
namespace detail
{
namespace miniaudio
{

namespace
{
/// The samples the curve runs through, for each channel: it plays between the middle two.
constexpr std::uint32_t curve_points = 4;

/// Input frames held back before the first output: the curve needs the two after where it plays.
constexpr std::uint32_t lead_in_frames = 3;

/// Positions count in frames above these bits, and how far between two frames below them.
constexpr std::uint32_t fraction_bits = 32;
constexpr std::uint64_t one_frame = std::uint64_t(1) << fraction_bits;

/// Turns a fraction moved down one bit, so that it fits a signed integer, into 0 up to 1.
constexpr float fraction_scale = 1.0f / 2147483648.0f;

/// The output frames worked out at a time, sized to stay on the stack of the audio thread.
constexpr std::uint32_t batch_frames = 64;

constexpr float one_third = 1.0f / 3.0f;
constexpr float one_sixth = 1.0f / 6.0f;

/// The resampler's memory, in the heap miniaudio gives it, with each channel's points behind it.
struct state
{
    std::uint32_t channels;
    std::uint32_t frames_held;
    /// Input frames per output frame.
    std::uint64_t step;
    /// How far past the second point it plays: under one frame once it has taken in what it needs.
    std::uint64_t position;

    auto get_points() -> float*
    {
        return reinterpret_cast<float*>(this + 1);
    }
};

/// One call to the resampler.
struct block
{
    state& resampler;
    const float* input;
    float* output;
    ma_uint64 input_frames;
    ma_uint64 output_frames;
    ma_uint64 used;
    ma_uint64 made;
};

auto get_step(ma_uint32 rate_in, ma_uint32 rate_out) -> std::uint64_t
{
    const double step = double(rate_in) / double(rate_out) * double(one_frame) + 0.5;
    return std::max(std::uint64_t(step), std::uint64_t(1));
}

/// Takes in one input frame: every channel's points move along by one.
void push_frame(state& resampler, const float* frame)
{
    float* points = resampler.get_points();
    for(std::uint32_t channel = 0; channel < resampler.channels; ++channel)
    {
        float* channel_points = points + channel * curve_points;
        channel_points[0] = channel_points[1];
        channel_points[1] = channel_points[2];
        channel_points[2] = channel_points[3];
        channel_points[3] = frame != nullptr ? frame[channel] : 0.0f;
    }
}

/// The weights of the 4-point Lagrange polynomial: it passes through every sample, so a sound at its
/// own rate stays exactly as it is, and images fall 16 dB below Catmull-Rom's on low tones.
struct curve_weights
{
    float w0;
    float w1;
    float w2;
    float w3;
};

auto get_weights(float t) -> curve_weights
{
    const float t2 = t * t;
    const float t3 = t2 * t;
    return {-t * one_third + 0.5f * t2 - t3 * one_sixth, 1.0f - 0.5f * t - t2 + 0.5f * t3, t + 0.5f * t2 - 0.5f * t3, -t * one_sixth + t3 * one_sixth};
}

auto get_fraction(std::uint64_t position) -> float
{
    return float(std::int32_t(std::uint32_t(position) >> 1)) * fraction_scale;
}

/// Takes in frames until the curve can play the next output: false when the input runs out first.
auto take_frames_for_next_output(block& current) -> bool
{
    auto& resampler = current.resampler;
    while(resampler.frames_held < lead_in_frames || resampler.position >= one_frame)
    {
        if(current.used == current.input_frames)
        {
            return false;
        }
        // Only the first frames of a block need the points kept from the last one: after that the
        // curve reads straight from the input, and the points catch up at the end.
        if(current.used < curve_points)
        {
            push_frame(resampler, current.input != nullptr ? current.input + current.used * resampler.channels : nullptr);
        }
        ++current.used;
        if(resampler.frames_held < lead_in_frames)
        {
            ++resampler.frames_held;
        }
        else
        {
            resampler.position -= one_frame;
        }
    }
    return true;
}

/// Plays one output frame from the points kept from the last block.
void write_frame_from_points(block& current)
{
    auto& resampler = current.resampler;
    if(current.output != nullptr)
    {
        const float* points = resampler.get_points();
        float* out = current.output + current.made * resampler.channels;
        const auto weights = get_weights(get_fraction(resampler.position));
        for(std::uint32_t channel = 0; channel < resampler.channels; ++channel)
        {
            const float* first = points + channel * curve_points;
            out[channel] = first[0] * weights.w0 + first[1] * weights.w1 + first[2] * weights.w2 + first[3] * weights.w3;
        }
    }
    ++current.made;
    resampler.position += resampler.step;
}

/// Plays a batch of output frames: the weights come first in a loop of their own, which the compiler
/// can run over several samples at once.
void write_batch(const float* window, std::uint32_t channels, std::uint64_t& position, std::uint64_t step, float* output, std::uint32_t frames)
{
    std::uint32_t offsets[batch_frames];
    std::uint32_t fractions[batch_frames];
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        offsets[frame] = std::uint32_t(position >> fraction_bits) * channels;
        fractions[frame] = std::uint32_t(position) >> 1;
        position += step;
    }
    float w0[batch_frames];
    float w1[batch_frames];
    float w2[batch_frames];
    float w3[batch_frames];
    for(std::uint32_t frame = 0; frame < frames; ++frame)
    {
        const auto weights = get_weights(float(std::int32_t(fractions[frame])) * fraction_scale);
        w0[frame] = weights.w0;
        w1[frame] = weights.w1;
        w2[frame] = weights.w2;
        w3[frame] = weights.w3;
    }
    for(std::uint32_t channel = 0; channel < channels; ++channel)
    {
        for(std::uint32_t frame = 0; frame < frames; ++frame)
        {
            const float* first = window + offsets[frame] + channel;
            output[frame * channels + channel] = first[0] * w0[frame] + first[channels] * w1[frame] + first[2 * channels] * w2[frame] + first[3 * channels] * w3[frame];
        }
    }
}

/// Plays every output frame it can with the curve inside the input. A sound at its own rate on a
/// whole frame has nothing to work out, which is the usual case, so it only copies.
void write_frames_from_input(block& current)
{
    auto& resampler = current.resampler;
    const std::uint32_t channels = resampler.channels;
    const ma_uint64 frames_left = current.input_frames - current.used;
    const ma_uint64 possible = (((frames_left + 1) << fraction_bits) - resampler.position + resampler.step - 1) / resampler.step;
    const ma_uint64 count = std::min(current.output_frames - current.made, possible);
    const float* window = current.input + (current.used - curve_points) * channels;
    float* out = current.output + current.made * channels;
    std::uint64_t position = resampler.position;
    if(resampler.step == one_frame && position == 0)
    {
        std::copy_n(window + channels, count * channels, out);
        position = count << fraction_bits;
    }
    else
    {
        for(ma_uint64 done = 0; done < count;)
        {
            const auto frames = std::uint32_t(std::min(count - done, ma_uint64(batch_frames)));
            write_batch(window, channels, position, resampler.step, out + done * channels, frames);
            done += frames;
        }
    }
    const ma_uint64 moved = std::min<ma_uint64>(position >> fraction_bits, frames_left);
    resampler.position = position - (moved << fraction_bits);
    current.used += moved;
    current.made += count;
}

/// The next block starts from the last points of this one.
void keep_last_points(block& current)
{
    if(current.used < curve_points)
    {
        return;
    }
    float* points = current.resampler.get_points();
    const std::uint32_t channels = current.resampler.channels;
    for(std::uint32_t channel = 0; channel < channels; ++channel)
    {
        for(std::uint32_t point = 0; point < curve_points; ++point)
        {
            points[channel * curve_points + point] = current.input != nullptr ? current.input[(current.used - curve_points + point) * channels + channel] : 0.0f;
        }
    }
}

auto on_get_heap_size(void* /*user_data*/, const ma_resampler_config* config, size_t* heap_size) -> ma_result
{
    *heap_size = sizeof(state) + sizeof(float) * curve_points * config->channels;
    return MA_SUCCESS;
}

auto on_init(void* /*user_data*/, const ma_resampler_config* config, void* heap, ma_resampling_backend** backend) -> ma_result
{
    if(config->format != ma_format_f32)
    {
        return MA_FORMAT_NOT_SUPPORTED;
    }
    auto* resampler = new(heap) state{config->channels, 0, get_step(config->sampleRateIn, config->sampleRateOut), 0};
    std::fill_n(resampler->get_points(), curve_points * config->channels, 0.0f);
    *backend = resampler;
    return MA_SUCCESS;
}

void on_uninit(void* /*user_data*/, ma_resampling_backend* /*backend*/, const ma_allocation_callbacks* /*callbacks*/)
{
    // The state lives in miniaudio's heap, and holds nothing else to let go of.
}

auto on_process(void* /*user_data*/, ma_resampling_backend* backend, const void* frames_in, ma_uint64* frame_count_in, void* frames_out, ma_uint64* frame_count_out)
    -> ma_result
{
    block current{*static_cast<state*>(backend), static_cast<const float*>(frames_in), static_cast<float*>(frames_out), *frame_count_in, *frame_count_out, 0, 0};
    while(current.made < current.output_frames && take_frames_for_next_output(current))
    {
        if(current.used >= curve_points && current.input != nullptr && current.output != nullptr)
        {
            write_frames_from_input(current);
        }
        else
        {
            write_frame_from_points(current);
        }
    }
    keep_last_points(current);
    *frame_count_in = current.used;
    *frame_count_out = current.made;
    return MA_SUCCESS;
}

auto on_set_rate(void* /*user_data*/, ma_resampling_backend* backend, ma_uint32 rate_in, ma_uint32 rate_out) -> ma_result
{
    static_cast<state*>(backend)->step = get_step(rate_in, rate_out);
    return MA_SUCCESS;
}

auto on_get_input_latency(void* /*user_data*/, const ma_resampling_backend* /*backend*/) -> ma_uint64
{
    return lead_in_frames - 1;
}

auto on_get_output_latency(void* /*user_data*/, const ma_resampling_backend* /*backend*/) -> ma_uint64
{
    return 0;
}

auto on_get_required_input_frame_count(void* /*user_data*/, const ma_resampling_backend* backend, ma_uint64 output_frames, ma_uint64* input_frames) -> ma_result
{
    const auto& resampler = *static_cast<const state*>(backend);
    const auto lead_in = lead_in_frames - std::min(resampler.frames_held, lead_in_frames);
    *input_frames = lead_in + ((resampler.position + output_frames * resampler.step + one_frame - 1) >> fraction_bits);
    return MA_SUCCESS;
}

auto on_get_expected_output_frame_count(void* /*user_data*/, const ma_resampling_backend* backend, ma_uint64 input_frames, ma_uint64* output_frames) -> ma_result
{
    const auto& resampler = *static_cast<const state*>(backend);
    *output_frames = (input_frames << fraction_bits) / resampler.step;
    return MA_SUCCESS;
}

auto on_reset(void* /*user_data*/, ma_resampling_backend* backend) -> ma_result
{
    auto& resampler = *static_cast<state*>(backend);
    resampler.frames_held = 0;
    resampler.position = 0;
    std::fill_n(resampler.get_points(), curve_points * resampler.channels, 0.0f);
    return MA_SUCCESS;
}
} // namespace

auto get_cubic_resampler() -> ma_resampling_backend_vtable*
{
    static ma_resampling_backend_vtable vtable{on_get_heap_size,
                                               on_init,
                                               on_uninit,
                                               on_process,
                                               on_set_rate,
                                               on_get_input_latency,
                                               on_get_output_latency,
                                               on_get_required_input_frame_count,
                                               on_get_expected_output_frame_count,
                                               on_reset};
    return &vtable;
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
