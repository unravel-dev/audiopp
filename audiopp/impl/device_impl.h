#pragma once

#include "../backend.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace audio
{
namespace detail
{
class effect_impl;
class listener_impl;
class source_impl;

//-----------------------------------------------------------------------------
/// What a backend does for audio::device. It also makes the objects that belong
/// to the device, so that sources, listeners and effects need no argument to say
/// which backend they play on.
//-----------------------------------------------------------------------------
class device_impl
{
public:
    virtual ~device_impl() = default;

    virtual auto get_backend() const -> backend_type = 0;

    virtual void enable() = 0;
    virtual void disable() = 0;
    virtual auto is_valid() const -> bool = 0;

    virtual auto pause() -> bool = 0;
    virtual void resume() = 0;
    virtual auto is_paused() const -> bool = 0;

    virtual auto is_connected() const -> bool = 0;
    virtual auto holds_sources_on_disconnect() const -> bool = 0;
    virtual auto reconnect() -> bool = 0;

    virtual auto render(float* output, std::size_t frames) -> bool = 0;
    virtual auto get_sample_rate() const -> std::uint32_t = 0;
    virtual auto get_channels() const -> std::uint32_t = 0;

    virtual auto get_device_id() const -> const std::string& = 0;
    virtual auto get_version() const -> const std::string& = 0;
    virtual auto get_vendor() const -> const std::string& = 0;
    virtual auto get_extensions() const -> const std::string& = 0;

    virtual auto create_source() -> std::unique_ptr<source_impl> = 0;
    virtual auto create_listener() -> std::unique_ptr<listener_impl> = 0;
    virtual auto create_effect() -> std::unique_ptr<effect_impl> = 0;
};

//-----------------------------------------------------------------------------
/// Sets the device new sources, listeners and effects belong to.
//-----------------------------------------------------------------------------
void set_active_device(device_impl* device) noexcept;

//-----------------------------------------------------------------------------
/// Gets the open device. Throws audio::exception when none is open.
//-----------------------------------------------------------------------------
auto get_active_device() -> device_impl&;

} // namespace detail
} // namespace audio
