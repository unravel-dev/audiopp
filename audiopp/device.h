#pragma once
#include "backend.h"

#include <cstddef>
#include <cstdint>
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
/// The id of a device that plays to nothing, at real time and with no sound card.
/// OpenAL picks its backend once per run, so there it has to be the first device
/// the run opens: a later one throws.
//-----------------------------------------------------------------------------
constexpr const char* null_device_id = "audiopp.null";

//-----------------------------------------------------------------------------
/// How a device opens.
//-----------------------------------------------------------------------------
struct device_config
{
    /// The library that plays the sound.
    backend_type backend{get_default_backend()};

    /// The device to open: empty for the system's default, or null_device_id.
    std::string id{};

    /// Nothing plays and no time passes by itself: device::render makes the sound.
    bool is_offline{};

    /// An offline device's output rate, in hertz.
    std::uint32_t offline_sample_rate{48000};

    /// An offline device's output channels: 1 or 2.
    std::uint32_t offline_channels{2};
};

//-----------------------------------------------------------------------------
/// Main Class Declarations
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
/// Wrapper over the audio device and audio context. Can enumerate and query
/// device properties. One device can be open at a time, and the thread that
/// opens it is the one that makes every audio call until it closes. Sources,
/// listeners and effects belong to the open device and must not outlive it.
//-----------------------------------------------------------------------------
class device
{
public:
    //-----------------------------------------------------------------------------
    /// Initializes a device with the specified id, on the default backend.
    /// Omitting the id means default device.
    //-----------------------------------------------------------------------------
    device(const std::string& id = {});

    //-----------------------------------------------------------------------------
    /// Initializes a device as the config says. Throws audio::exception when the
    /// backend is not in this build or the device does not open.
    //-----------------------------------------------------------------------------
    explicit device(const device_config& config);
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
    /// Gets the library that plays this device's sound.
    //-----------------------------------------------------------------------------
    auto get_backend() const -> backend_type;

    //-----------------------------------------------------------------------------
    /// Pauses the device: its output stops and nothing is mixed until resume().
    /// Sources keep their state and playback positions. Returns false when the
    /// device cannot pause.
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
    /// playback positions. Returns false when no device opens.
    //-----------------------------------------------------------------------------
    auto reconnect() -> bool;

    //-----------------------------------------------------------------------------
    /// Makes the next frames of an offline device's sound, advancing every source.
    /// The output holds frames * get_channels() floats, and does not clip. Returns
    /// false on a device that is not offline.
    //-----------------------------------------------------------------------------
    auto render(float* output, std::size_t frames) -> bool;

    //-----------------------------------------------------------------------------
    /// Gets the rate the device mixes at, in hertz.
    //-----------------------------------------------------------------------------
    auto get_sample_rate() const -> std::uint32_t;

    //-----------------------------------------------------------------------------
    /// Gets the channels the device mixes.
    //-----------------------------------------------------------------------------
    auto get_channels() const -> std::uint32_t;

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
    static auto enumerate_playback_devices(backend_type backend = get_default_backend()) -> std::vector<std::string>;

    //-----------------------------------------------------------------------------
    /// Enumerate all capture devices available on the system.
    //-----------------------------------------------------------------------------
    static auto enumerate_capture_devices(backend_type backend = get_default_backend()) -> std::vector<std::string>;

    //-----------------------------------------------------------------------------
    /// Enumerate the default playback device available on the system.
    //-----------------------------------------------------------------------------
    static auto default_playback_device(backend_type backend = get_default_backend()) -> std::string;

    //-----------------------------------------------------------------------------
    /// Enumerate the dafault capture devices available on the system.
    //-----------------------------------------------------------------------------
    static auto default_capture_device(backend_type backend = get_default_backend()) -> std::string;

    //-----------------------------------------------------------------------------
    /// Enumerate and devices.
    //-----------------------------------------------------------------------------
    static void print_devices(backend_type backend = get_default_backend());

private:
    /// pimpl idiom
    std::unique_ptr<detail::device_impl> impl_;
};
} // namespace audio
