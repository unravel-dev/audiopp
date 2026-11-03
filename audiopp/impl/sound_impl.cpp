#include "sound_impl.h"

#include "source_impl.h"

#include <algorithm>
#include <utility>

namespace audio
{
namespace detail
{

sound_impl::sound_impl(std::vector<std::uint8_t>&& samples, sound_info&& info, bool stream)
    : samples_(std::move(samples))
    , info_(std::move(info))
    , is_valid_(!samples_.empty())
    , is_stream_(stream)
{
}

sound_impl::~sound_impl()
{
    unbind_from_all_sources();
}

auto sound_impl::is_valid() const -> bool
{
    return is_valid_;
}

auto sound_impl::is_stream() const -> bool
{
    return is_stream_;
}

auto sound_impl::get_info() const -> const sound_info&
{
    return info_;
}

auto sound_impl::get_samples() -> std::vector<std::uint8_t>&
{
    return samples_;
}

auto sound_impl::get_backend_data() const -> backend_data*
{
    return backend_data_.get();
}

void sound_impl::set_backend_data(std::unique_ptr<backend_data> data)
{
    backend_data_ = std::move(data);
}

void sound_impl::add_source(source_impl* source)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sources_.push_back(source);
}

void sound_impl::remove_source(source_impl* source)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sources_.erase(std::remove(sources_.begin(), sources_.end(), source), sources_.end());
}

auto sound_impl::get_sources() const -> std::vector<source_impl*>
{
    std::lock_guard<std::mutex> lock(mutex_);
    return sources_;
}

void sound_impl::unbind_from_all_sources()
{
    for(auto* source : get_sources())
    {
        source->unbind();
    }
}

} // namespace detail
} // namespace audio
