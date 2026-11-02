#pragma once
#include <memory>
#include <string>
#include <vector>

namespace audio
{
namespace detail
{
class device_impl;
}
//-----------------------------------------------------------------------------
// Main Class Declarations
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
/// Wrapper over the audio device and audio context. Can enumerate and query
/// device properties.
//-----------------------------------------------------------------------------
class device
{
public:
    //-----------------------------------------------------------------------------
    /// Initializes a devicee with the specified id.
    /// Omitting the id means default device.
    //-----------------------------------------------------------------------------
    device(const std::string& id = {});
    ~device();

    //-----------------------------------------------------------------------------
    /// Sets the current context.
    //-----------------------------------------------------------------------------
    void enable();

    //-----------------------------------------------------------------------------
    /// Un - sets the current context.
    //-----------------------------------------------------------------------------
    void disable();

    //-----------------------------------------------------------------------------
    /// Checks whether the device and context are valid.
    //-----------------------------------------------------------------------------
    auto is_valid() const -> bool;

    //-----------------------------------------------------------------------------
    /// Pauses the device: its output stops and nothing is mixed until resume().
    /// Sources keep their state and playback positions. Returns false when the
    /// device cannot pause (it lacks ALC_SOFT_pause_device).
    //-----------------------------------------------------------------------------
    auto pause() -> bool;

    //-----------------------------------------------------------------------------
    /// Resumes a paused device.
    //-----------------------------------------------------------------------------
    void resume();

    //-----------------------------------------------------------------------------
    /// Checks whether the device is paused.
    //-----------------------------------------------------------------------------
    auto is_paused() const -> bool;

    //-----------------------------------------------------------------------------
    /// Checks whether the device still plays. It stops when it goes away, such as
    /// unplugged headphones, and on Android on any change of the audio route.
    //-----------------------------------------------------------------------------
    auto is_connected() const -> bool;

    //-----------------------------------------------------------------------------
    /// Checks whether sources wait through a lost device, so reconnect() finds them
    /// where they were. Without it a lost device stops them.
    //-----------------------------------------------------------------------------
    auto holds_sources_on_disconnect() const -> bool;

    //-----------------------------------------------------------------------------
    /// Moves playback to the device this one was opened for, which for the default
    /// device means the system's current default. Sources keep their state and
    /// playback positions. Returns false when no device opens or the device lacks
    /// ALC_SOFT_reopen_device.
    //-----------------------------------------------------------------------------
    auto reconnect() -> bool;

    //-----------------------------------------------------------------------------
    /// Gets the id of the selected device.
    //-----------------------------------------------------------------------------
    auto get_device_id() const -> const std::string&;

    //-----------------------------------------------------------------------------
    /// Gets vendor.
    //-----------------------------------------------------------------------------
    auto get_vendor() const -> const std::string&;

    //-----------------------------------------------------------------------------
    /// Gets get_version.
    //-----------------------------------------------------------------------------
    auto get_version() const -> const std::string&;

    //-----------------------------------------------------------------------------
    /// Gets available extensions.
    //-----------------------------------------------------------------------------
    auto get_extensions() const -> const std::string&;

    //-----------------------------------------------------------------------------
    /// Enumerate all playback devices available on the system.
    //-----------------------------------------------------------------------------
    static auto enumerate_playback_devices() -> std::vector<std::string>;

    //-----------------------------------------------------------------------------
    /// Enumerate all capture devices available on the system.
    //-----------------------------------------------------------------------------
    static auto enumerate_capture_devices() -> std::vector<std::string>;

    //-----------------------------------------------------------------------------
    /// Enumerate the default playback device available on the system.
    //-----------------------------------------------------------------------------
    static auto default_playback_device() -> std::string;

    //-----------------------------------------------------------------------------
    /// Enumerate the dafault capture devices available on the system.
    //-----------------------------------------------------------------------------
    static auto default_capture_device() -> std::string;

    //-----------------------------------------------------------------------------
    /// Enumerate and devices.
    //-----------------------------------------------------------------------------
    static void print_devices();

private:
    /// pimpl idiom
    std::unique_ptr<detail::device_impl> impl_;
};
} // namespace audio
