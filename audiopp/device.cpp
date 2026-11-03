#include "device.h"
#include "exception.h"
#include "impl/device_impl.h"
#include "impl/thread_check.h"
#include "logger.h"

#if AUDIOPP_HAS_OPENAL
#include "impl/openal/device_impl.h"
#endif
#if AUDIOPP_HAS_MINIAUDIO
#include "impl/miniaudio/device_impl.h"
#endif

#include <thread>

namespace audio
{

namespace
{
auto get_empty() -> const std::string&
{
    static std::string empty;
    return empty;
}

auto create_impl(const device_config& config) -> std::unique_ptr<detail::device_impl>
{
    switch(config.backend)
    {
#if AUDIOPP_HAS_OPENAL
        case backend_type::openal:
            return std::make_unique<detail::openal::device_impl>(config);
#endif
#if AUDIOPP_HAS_MINIAUDIO
        case backend_type::miniaudio:
            return std::make_unique<detail::miniaudio::device_impl>(config);
#endif
        default:
            throw exception(std::string("This build has no ") + get_backend_name(config.backend) + " audio backend.");
    }
}

auto make_config(const std::string& id) -> device_config
{
    device_config config;
    config.id = id;
    return config;
}
} // namespace

device::device(const std::string& id)
    : device(make_config(id))
{
}

device::device(const device_config& config)
{
    if(detail::has_context_thread())
    {
        throw exception("An audio device is already open.");
    }
    detail::set_context_thread(std::this_thread::get_id());
    try
    {
        impl_ = create_impl(config);
    }
    catch(...)
    {
        detail::set_context_thread(std::thread::id{});
        throw;
    }
    detail::set_active_device(impl_.get());
}

device::~device()
{
    detail::set_active_device(nullptr);
    impl_.reset();
    detail::set_context_thread(std::thread::id{});
}

void device::enable()
{
    if(impl_)
    {
        impl_->enable();
    }
}

void device::disable()
{
    if(impl_)
    {
        impl_->disable();
    }
}

auto device::is_valid() const -> bool
{
    return impl_ && impl_->is_valid();
}

auto device::get_backend() const -> backend_type
{
    return impl_ ? impl_->get_backend() : get_default_backend();
}

auto device::pause() -> bool
{
    return impl_ && impl_->pause();
}

void device::resume()
{
    if(impl_)
    {
        impl_->resume();
    }
}

auto device::is_paused() const -> bool
{
    return impl_ && impl_->is_paused();
}

auto device::is_connected() const -> bool
{
    return impl_ && impl_->is_connected();
}

auto device::holds_sources_on_disconnect() const -> bool
{
    return impl_ && impl_->holds_sources_on_disconnect();
}

auto device::reconnect() -> bool
{
    return impl_ && impl_->reconnect();
}

auto device::render(float* output, std::size_t frames) -> bool
{
    return impl_ && output != nullptr && impl_->render(output, frames);
}

auto device::get_sample_rate() const -> std::uint32_t
{
    return impl_ ? impl_->get_sample_rate() : 0;
}

auto device::get_channels() const -> std::uint32_t
{
    return impl_ ? impl_->get_channels() : 0;
}

auto device::get_device_id() const -> const std::string&
{
    if(impl_)
    {
        return impl_->get_device_id();
    }
    return get_empty();
}

auto device::get_vendor() const -> const std::string&
{
    if(impl_)
    {
        return impl_->get_vendor();
    }
    return get_empty();
}

auto device::get_version() const -> const std::string&
{
    if(impl_)
    {
        return impl_->get_version();
    }
    return get_empty();
}

auto device::get_extensions() const -> const std::string&
{
    if(impl_)
    {
        return impl_->get_extensions();
    }
    return get_empty();
}

auto device::enumerate_playback_devices(backend_type backend) -> std::vector<std::string>
{
    switch(backend)
    {
#if AUDIOPP_HAS_OPENAL
        case backend_type::openal:
            return detail::openal::device_impl::enumerate_playback_devices();
#endif
#if AUDIOPP_HAS_MINIAUDIO
        case backend_type::miniaudio:
            return detail::miniaudio::device_impl::enumerate_playback_devices();
#endif
        default:
            return {};
    }
}

auto device::enumerate_capture_devices(backend_type backend) -> std::vector<std::string>
{
    switch(backend)
    {
#if AUDIOPP_HAS_OPENAL
        case backend_type::openal:
            return detail::openal::device_impl::enumerate_capture_devices();
#endif
#if AUDIOPP_HAS_MINIAUDIO
        case backend_type::miniaudio:
            return detail::miniaudio::device_impl::enumerate_capture_devices();
#endif
        default:
            return {};
    }
}

auto device::default_playback_device(backend_type backend) -> std::string
{
    switch(backend)
    {
#if AUDIOPP_HAS_OPENAL
        case backend_type::openal:
            return detail::openal::device_impl::default_playback_device();
#endif
#if AUDIOPP_HAS_MINIAUDIO
        case backend_type::miniaudio:
            return detail::miniaudio::device_impl::default_playback_device();
#endif
        default:
            return {};
    }
}

auto device::default_capture_device(backend_type backend) -> std::string
{
    switch(backend)
    {
#if AUDIOPP_HAS_OPENAL
        case backend_type::openal:
            return detail::openal::device_impl::default_capture_device();
#endif
#if AUDIOPP_HAS_MINIAUDIO
        case backend_type::miniaudio:
            return detail::miniaudio::device_impl::default_capture_device();
#endif
        default:
            return {};
    }
}

void device::print_devices(backend_type backend)
{
    info() << "------------------------------------------";
    info() << "Audio backend: " << get_backend_name(backend);

    auto playback_devices = enumerate_playback_devices(backend);
    info() << "Supported audio playback devices:";
    for(const auto& dev : playback_devices)
    {
        info() << "-- " << dev;
    }
    auto default_playback = default_playback_device(backend);
    info() << "Default audio playback device:";
    info() << "-- " << default_playback;

    auto capture_devices = enumerate_capture_devices(backend);
    info() << "Supported audio capture devices:";
    for(const auto& dev : capture_devices)
    {
        info() << "-- " << dev;
    }

    auto default_capture = default_capture_device(backend);
    info() << "Default audio capture device:";
    info() << "-- " << default_capture;
    info() << "------------------------------------------";
}
} // namespace audio
