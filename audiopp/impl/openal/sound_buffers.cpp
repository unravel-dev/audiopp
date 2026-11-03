#include "sound_buffers.h"
#include "../../logger.h"
#include "check.h"
#include "source_impl.h"
#include <algorithm>
#include <chrono>
#include <memory>

namespace audio
{
namespace detail
{
namespace openal
{

namespace
{
auto get_format(const sound_info& info) -> ALenum
{
    ALenum format = 0;
    switch(info.channels)
    {
        case 1:
        {
            switch(info.bits_per_sample)
            {
                case 8:
                    format = AL_FORMAT_MONO8;
                    break;
                case 16:
                    format = AL_FORMAT_MONO16;
                    break;
                default:
                    error() << "Unsupported bits per sample count : " << uint32_t(info.bits_per_sample);
                    break;
            }
        }
        break;

        case 2:
        {
            switch(info.bits_per_sample)
            {
                case 8:
                    format = AL_FORMAT_STEREO8;
                    break;
                case 16:
                    format = AL_FORMAT_STEREO16;
                    break;
                default:
                    error() << "Unsupported bits per sample count : " << uint32_t(info.bits_per_sample);
                    break;
            }
        }
        break;

        default:
            error() << "Unsupported channel count : " << uint32_t(info.channels);
            break;
    }

    return format;
}
} // namespace

using namespace std::chrono_literals;

auto sound_buffers::get(sound_impl& sound) -> sound_buffers&
{
    auto* buffers = static_cast<sound_buffers*>(sound.get_backend_data());
    if(buffers == nullptr)
    {
        auto created = std::make_unique<sound_buffers>(sound);
        buffers = created.get();
        sound.set_backend_data(std::move(created));
    }
    return *buffers;
}

sound_buffers::sound_buffers(sound_impl& sound)
    : sound_(sound)
{
}

sound_buffers::~sound_buffers()
{
    // A sound can outlive the device, which took the buffers with it.
    if(!handles_.empty() && has_context_thread())
    {
        al_check(alDeleteBuffers(ALsizei(handles_.size()), handles_.data()));
    }
}

auto sound_buffers::upload_chunk() -> bool
{
    if(sound_.is_stream())
    {
        return upload_chunk(get_byte_size_for(1s));
    }

    return upload_chunk(sound_.get_samples().size());
}

auto sound_buffers::upload_chunk(std::size_t desired_size) -> bool
{
    auto& samples = sound_.get_samples();
    if(samples.empty())
    {
        return false;
    }

    // get the actual chunk size depending on how much is left in the buffer
    auto chunk_size = std::min(samples.size() - data_offset_, desired_size);
    auto format = get_format(sound_.get_info());

    native_handle_type h{0};
    al_check(alGenBuffers(1, &h));
    al_check(alBufferData(h, format, samples.data() + data_offset_, ALsizei(chunk_size), ALsizei(sound_.get_info().sample_rate)));

    // add the handle for bookkeeping
    handles_.emplace_back(h);

    data_offset_ += chunk_size;

    // enqueue the newly created buffer
    // to all the bound sources
    for(auto* source : sound_.get_sources())
    {
        static_cast<source_impl*>(source)->enqueue_buffers(&handles_.back(), 1);
    }

    if(data_offset_ == samples.size())
    {
        // force deallocate and clear out the data
        std::vector<uint8_t>().swap(samples);
        data_offset_ = 0;
    }

    return true;
}

auto sound_buffers::upload_until(std::size_t desired_size) -> bool
{
    if(data_offset_ >= desired_size)
    {
        return true;
    }
    auto left_size = desired_size - data_offset_;
    return upload_chunk(left_size);
}

auto sound_buffers::get_byte_size_for(duration_t desired_duration) const -> std::size_t
{
    const auto& info = sound_.get_info();
    auto bytes_per_sample = info.bits_per_sample / 8u;
    return static_cast<std::size_t>(desired_duration.count() * double(info.sample_rate * info.channels * bytes_per_sample));
}

auto sound_buffers::native_handles() const -> const std::vector<native_handle_type>&
{
    return handles_;
}

} // namespace openal
} // namespace detail
} // namespace audio
