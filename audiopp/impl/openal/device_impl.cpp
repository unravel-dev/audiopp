#include "device_impl.h"

#include "../../exception.h"
#include "../../logger.h"
#include "check.h"
#include "effect_impl.h"
#include "listener_impl.h"
#include "source_impl.h"

#include <al.h>
#include <efx.h>

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace audio
{
namespace detail
{
namespace openal
{

namespace
{
/// AL_SOFTX_hold_on_disconnect, which openal-soft does not declare in its public headers yet.
constexpr ALenum STOP_SOURCES_ON_DISCONNECT = 0x19AB;

/// How many effects one source can send to, as source_impl offers them.
constexpr ALint AUXILIARY_SENDS = ALint(max_effect_sends);

/// The environment variable and value that select openal-soft's silent backend.
constexpr const char* DRIVERS_VARIABLE = "ALSOFT_DRIVERS";
constexpr const char* NULL_DRIVER = "null";
/// The name of the only device openal-soft's silent backend has.
constexpr const char* NULL_DEVICE_NAME = "No Output";

auto al_has_extension(ALCdevice* dev, const char* ext) -> bool
{
    return (alcIsExtensionPresent(dev, ext) == ALC_TRUE); // ALC_TRUE
}

auto al_get_string(ALCdevice* dev, ALenum e) -> std::string
{
    auto result = reinterpret_cast<const char*>(alcGetString(dev, e));
    if(result)
    {
        return result;
    }

    return {};
}

auto al_get_strings(ALCdevice* dev, ALenum e) -> std::vector<std::string>
{
    std::vector<std::string> output;

    auto result = reinterpret_cast<const char*>(alcGetString(dev, e));

    if(result)
    {
        while(!std::string(result).empty())
        {
            output.emplace_back(result);
            result += output.back().size() + 1;
        }
    }

    return output;
}

auto al_device_name(ALCdevice* dev) -> std::string
{
    const bool can_enumerate = al_has_extension(dev, "ALC_ENUMERATE_ALL_EXT");
    return al_get_string(dev, can_enumerate ? ALC_ALL_DEVICES_SPECIFIER : ALC_DEVICE_SPECIFIER);
}

auto al_version() -> std::string
{
    std::stringstream ss;
    auto version = alGetString(AL_VERSION);
    if(version != nullptr)
    {
        ss << "OpenAL version: " << version;
    }
    return ss.str();
}

auto al_vendor() -> std::string
{
    std::stringstream ss;
    auto vendor = alGetString(AL_VENDOR);
    if(vendor != nullptr)
    {
        ss << "OpenAL vendor: " << vendor;
    }
    return ss.str();
}

auto al_extensions() -> std::string
{
    std::stringstream ss;
    auto extensions = alGetString(AL_EXTENSIONS);
    if(extensions != nullptr)
    {
        ss << "OpenAL extensions: " << extensions;
    }
    return ss.str();
}

auto alc_extensions(ALCdevice* dev) -> std::string
{
    std::stringstream ss;
    auto extensions = alcGetString(dev, ALC_EXTENSIONS);
    if(extensions != nullptr)
    {
        ss << "OpenALC extensions: " << extensions;
    }

    return ss.str();
}

auto alc_get_max_aux_slots_per_source(ALCdevice* dev) -> std::string
{
    std::stringstream ss;
    int max_aux_sends = 0;
    alcGetIntegerv(dev, ALC_MAX_AUXILIARY_SENDS, 1, &max_aux_sends);

    ss << "OpenALC max auxiliary send slots per source: " << max_aux_sends;
    return ss.str();
}

/// Makes the next device open with the silent backend. openal-soft reads the variable once, when
/// the process first uses it, so open_output_device checks that this worked.
void select_null_driver()
{
#ifdef _WIN32
    _putenv_s(DRIVERS_VARIABLE, NULL_DRIVER);
#else
    setenv(DRIVERS_VARIABLE, NULL_DRIVER, 1);
#endif
}
} // namespace

device_impl::device_impl(const device_config& config)
    : is_offline_(config.is_offline)
{
    if(is_offline_)
    {
        open_offline_device(config);
    }
    else
    {
        open_output_device(config.id);
    }

    version_ = al_version();
    vendor_ = al_vendor();
    extensions_ = al_extensions();

    info() << "-- " << version_;
    info() << "-- " << vendor_;
    info() << "-- " << extensions_;
    info() << "-- " << alc_extensions(device_.get());
    info() << "-- " << alc_get_max_aux_slots_per_source(device_.get());

    if(al_has_extension(device_.get(), "ALC_SOFT_pause_device"))
    {
        pause_device_ = reinterpret_cast<LPALCDEVICEPAUSESOFT>(alcGetProcAddress(device_.get(), "alcDevicePauseSOFT"));
        resume_device_ = reinterpret_cast<LPALCDEVICERESUMESOFT>(alcGetProcAddress(device_.get(), "alcDeviceResumeSOFT"));
    }

    if(al_has_extension(device_.get(), "ALC_SOFT_reopen_device"))
    {
        reopen_device_ = reinterpret_cast<LPALCREOPENDEVICESOFT>(alcGetProcAddress(device_.get(), "alcReopenDeviceSOFT"));
    }

    // Sources wait through a lost device and go on where they were once it reconnects, instead of stopping.
    if(alIsExtensionPresent("AL_SOFTX_hold_on_disconnect") == AL_TRUE)
    {
        al_check(alDisable(STOP_SOURCES_ON_DISCONNECT));
    }

    al_check(alDistanceModel(AL_LINEAR_DISTANCE));
}

device_impl::~device_impl() = default;

void device_impl::open_output_device(const std::string& id)
{
    const bool is_null = id == null_device_id;
    if(is_null)
    {
        select_null_driver();
    }
    requested_id_ = is_null ? std::string{} : id;

    // select device
    device_.reset(alcOpenDevice(requested_id_.empty() ? nullptr : requested_id_.c_str()));
    device_id_ = id;

    if(device_ == nullptr)
    {
        error() << "Cant open audio playback device: " << device_id_;
        throw audio::exception("Cant open audio playback device: " + device_id_);
    }

    device_id_ = al_device_name(device_.get());
    info() << "Selected audio playback device:";
    info() << "-- " << device_id_;

    if(is_null && device_id_.find(NULL_DEVICE_NAME) == std::string::npos)
    {
        throw audio::exception("OpenAL already chose its backend this run, so it cannot open the null device.");
    }

    const ALint attributes[] = {ALC_MAX_AUXILIARY_SENDS, AUXILIARY_SENDS, 0};
    const bool has_efx = al_has_extension(device_.get(), "ALC_EXT_EFX");
    create_context(has_efx ? attributes : nullptr);
}

void device_impl::open_offline_device(const device_config& config)
{
    const auto open_loopback = reinterpret_cast<LPALCLOOPBACKOPENDEVICESOFT>(alcGetProcAddress(nullptr, "alcLoopbackOpenDeviceSOFT"));
    render_samples_ = reinterpret_cast<LPALCRENDERSAMPLESSOFT>(alcGetProcAddress(nullptr, "alcRenderSamplesSOFT"));
    if(open_loopback == nullptr || render_samples_ == nullptr)
    {
        throw audio::exception("This OpenAL cannot render offline: it lacks ALC_SOFT_loopback.");
    }

    device_.reset(open_loopback(nullptr));
    if(device_ == nullptr)
    {
        throw audio::exception("Cant open an offline audio device.");
    }
    device_id_ = "Offline";
    offline_channels_ = config.offline_channels;

    const ALCint attributes[] = {ALC_FORMAT_CHANNELS_SOFT,
                                 config.offline_channels == 1 ? ALC_MONO_SOFT : ALC_STEREO_SOFT,
                                 ALC_FORMAT_TYPE_SOFT,
                                 ALC_FLOAT_SOFT,
                                 ALC_FREQUENCY,
                                 ALCint(config.offline_sample_rate),
                                 ALC_MAX_AUXILIARY_SENDS,
                                 AUXILIARY_SENDS,
                                 ALC_HRTF_SOFT,
                                 ALC_FALSE,
                                 ALC_OUTPUT_LIMITER_SOFT,
                                 ALC_FALSE,
                                 0};
    create_context(attributes);
}

void device_impl::create_context(const ALCint* attributes)
{
    // create context
    context_.reset(alcCreateContext(device_.get(), attributes));

    if(context_ == nullptr)
    {
        error() << "Cant create audio context for playback device: " << device_id_;
        throw audio::exception("Cant create audio context for playback device: " + device_id_);
    }
    enable();
}

auto device_impl::get_backend() const -> backend_type
{
    return backend_type::openal;
}

void device_impl::enable()
{
    al_check(alcMakeContextCurrent(context_.get()));
}

void device_impl::disable()
{
    al_check(alcMakeContextCurrent(nullptr));
}

auto device_impl::is_valid() const -> bool
{
    return (device_ != nullptr) && (context_ != nullptr);
}

auto device_impl::pause() -> bool
{
    if(is_offline_)
    {
        is_paused_ = true;
        return true;
    }
    if(pause_device_ == nullptr || resume_device_ == nullptr)
    {
        return false;
    }
    if(!is_paused_)
    {
        pause_device_(device_.get());
        is_paused_ = true;
    }
    return true;
}

void device_impl::resume()
{
    if(is_offline_)
    {
        is_paused_ = false;
        return;
    }
    if(resume_device_ == nullptr)
    {
        return;
    }
    if(!is_paused_)
    {
        return;
    }
    resume_device_(device_.get());
    is_paused_ = false;
}

auto device_impl::is_paused() const -> bool
{
    return is_paused_;
}

auto device_impl::is_connected() const -> bool
{
    ALCint connected = ALC_TRUE;
    alcGetIntegerv(device_.get(), ALC_CONNECTED, 1, &connected);
    return connected != ALC_FALSE;
}

auto device_impl::holds_sources_on_disconnect() const -> bool
{
    return alIsExtensionPresent("AL_SOFTX_hold_on_disconnect") == AL_TRUE &&
           alIsEnabled(STOP_SOURCES_ON_DISCONNECT) == AL_FALSE;
}

auto device_impl::reconnect() -> bool
{
    if(is_offline_)
    {
        return true;
    }
    if(reopen_device_ == nullptr)
    {
        return false;
    }
    const auto* id = requested_id_.empty() ? nullptr : requested_id_.c_str();
    // The call also returns true when the new device opened but failed to start; then it stays disconnected.
    if(reopen_device_(device_.get(), id, nullptr) == ALC_FALSE || !is_connected())
    {
        return false;
    }
    device_id_ = al_device_name(device_.get());
    info() << "Reconnected audio playback device:";
    info() << "-- " << device_id_;
    return true;
}

auto device_impl::render(float* output, std::size_t frames) -> bool
{
    if(!is_offline_)
    {
        return false;
    }
    if(is_paused_)
    {
        std::fill_n(output, frames * offline_channels_, 0.0f);
        return true;
    }
    render_samples_(device_.get(), output, ALCsizei(frames));
    return true;
}

auto device_impl::get_sample_rate() const -> std::uint32_t
{
    ALCint rate = 0;
    alcGetIntegerv(device_.get(), ALC_FREQUENCY, 1, &rate);
    return std::uint32_t(rate);
}

auto device_impl::get_channels() const -> std::uint32_t
{
    if(is_offline_)
    {
        return offline_channels_;
    }
    ALCint channels = 0;
    alcGetIntegerv(device_.get(), ALC_OUTPUT_MODE_SOFT, 1, &channels);
    switch(channels)
    {
        case ALC_MONO_SOFT:
            return 1;
        case ALC_QUAD_SOFT:
            return 4;
        case ALC_5POINT1_SOFT:
            return 6;
        case ALC_6POINT1_SOFT:
            return 7;
        case ALC_7POINT1_SOFT:
            return 8;
        default:
            return 2;
    }
}

auto device_impl::get_device_id() const -> const std::string&
{
    return device_id_;
}

auto device_impl::get_version() const -> const std::string&
{
    return version_;
}

auto device_impl::get_vendor() const -> const std::string&
{
    return vendor_;
}

auto device_impl::get_extensions() const -> const std::string&
{
    return extensions_;
}

auto device_impl::create_source() -> std::unique_ptr<detail::source_impl>
{
    return std::make_unique<source_impl>();
}

auto device_impl::create_listener() -> std::unique_ptr<detail::listener_impl>
{
    return std::make_unique<listener_impl>();
}

auto device_impl::create_effect() -> std::unique_ptr<detail::effect_impl>
{
    return std::make_unique<effect_impl>();
}

auto device_impl::enumerate_capture_devices() -> std::vector<std::string>
{
    return al_get_strings(nullptr, ALC_CAPTURE_DEVICE_SPECIFIER);
}

auto device_impl::default_capture_device() -> std::string
{
    return al_get_string(nullptr, ALC_CAPTURE_DEFAULT_DEVICE_SPECIFIER);
}

auto device_impl::enumerate_playback_devices() -> std::vector<std::string>
{
    bool can_enumerate = al_has_extension(nullptr, "ALC_ENUMERATE_ALL_EXT");

    if(can_enumerate)
    {
        return al_get_strings(nullptr, ALC_ALL_DEVICES_SPECIFIER);
    }

    return al_get_strings(nullptr, ALC_DEVICE_SPECIFIER);
}

auto device_impl::default_playback_device() -> std::string
{
    bool can_enumerate = al_has_extension(nullptr, "ALC_ENUMERATE_ALL_EXT");

    if(can_enumerate)
    {
        return al_get_string(nullptr, ALC_DEFAULT_ALL_DEVICES_SPECIFIER);
    }

    return al_get_string(nullptr, ALC_DEFAULT_DEVICE_SPECIFIER);
}

void device_impl::deleter::operator()(ALCdevice* obj)
{
    if(obj != nullptr)
    {
        alcCloseDevice(obj);
    }
}

void device_impl::deleter::operator()(ALCcontext* obj)
{
    if(obj != nullptr)
    {
        alcMakeContextCurrent(nullptr);
        alcDestroyContext(obj);
    }
}

} // namespace openal
} // namespace detail
} // namespace audio
