#include "device_impl.h"

#include "../../exception.h"
#include "../../logger.h"
#include "cubic_resampler.h"
#include "effect_impl.h"
#include "listener_impl.h"
#include "source_impl.h"
#include "spatial.h"

#include <algorithm>
#include <cstring>

namespace audio
{
namespace detail
{
namespace miniaudio
{

namespace
{
/// An offline device's processing size. A node with several output buses needs every one read in
/// the same chunks, or a bus read in smaller ones skips sound, so the graph has to have a fixed size:
/// a real device gives it its period.
constexpr ma_uint32 offline_period_frames = 480;

void check_result(ma_result result, const char* what)
{
    if(result != MA_SUCCESS)
    {
        throw audio::exception(std::string(what) + ": " + ma_result_description(result));
    }
}

/// A context of its own for a query made with no device open.
class scoped_context
{
public:
    scoped_context()
    {
        is_valid_ = ma_context_init(nullptr, 0, nullptr, &context_) == MA_SUCCESS;
    }

    ~scoped_context()
    {
        if(is_valid_)
        {
            ma_context_uninit(&context_);
        }
    }

    auto is_valid() const -> bool
    {
        return is_valid_;
    }

    auto get() -> ma_context&
    {
        return context_;
    }

private:
    ma_context context_{};
    bool is_valid_{false};
};

struct device_list
{
    ma_device_info* playback{};
    ma_uint32 playback_count{};
    ma_device_info* capture{};
    ma_uint32 capture_count{};
};

auto get_device_list(ma_context& context) -> device_list
{
    device_list list;
    if(ma_context_get_devices(&context, &list.playback, &list.playback_count, &list.capture, &list.capture_count) != MA_SUCCESS)
    {
        return device_list{};
    }
    return list;
}

auto get_names(const ma_device_info* devices, ma_uint32 count) -> std::vector<std::string>
{
    std::vector<std::string> names;
    names.reserve(count);
    for(ma_uint32 i = 0; i < count; ++i)
    {
        names.emplace_back(devices[i].name);
    }
    return names;
}

auto get_default_name(const ma_device_info* devices, ma_uint32 count) -> std::string
{
    for(ma_uint32 i = 0; i < count; ++i)
    {
        if(devices[i].isDefault != MA_FALSE)
        {
            return devices[i].name;
        }
    }
    return count > 0 ? std::string(devices[0].name) : std::string{};
}
} // namespace

device_impl::device_impl(const device_config& config)
    : is_offline_(config.is_offline)
    , version_("miniaudio " MA_VERSION_STRING)
    , vendor_("miniaudio")
{
    if(is_offline_)
    {
        channels_ = config.offline_channels;
        sample_rate_ = config.offline_sample_rate;
        device_id_ = "Offline";
        extensions_ = "offline";
    }
    else
    {
        const bool is_null = config.id == null_device_id;
        requested_id_ = is_null ? std::string{} : config.id;
        open_context(is_null);
        check_result(init_device(), "Cant open audio playback device");
        has_device_ = true;
        read_device_name();
        extensions_ = ma_get_backend_name(context_.backend);
        info() << "Selected audio playback device:";
        info() << "-- " << device_id_;
    }
    init_engine(config);
    info() << "-- " << version_ << " on " << extensions_;
}

device_impl::~device_impl()
{
    is_stopping_.store(true);
    if(has_device_)
    {
        ma_device_stop(&device_);
    }
    if(has_engine_)
    {
        ma_engine_uninit(&engine_);
    }
    if(has_device_)
    {
        ma_device_uninit(&device_);
    }
    if(has_context_)
    {
        ma_context_uninit(&context_);
    }
}

void device_impl::open_context(bool is_null)
{
    const ma_backend null_backend[] = {ma_backend_null};
    check_result(ma_context_init(is_null ? null_backend : nullptr, is_null ? 1 : 0, nullptr, &context_), "Cant start the audio backend");
    has_context_ = true;

    if(requested_id_.empty())
    {
        return;
    }
    const auto list = get_device_list(context_);
    for(ma_uint32 i = 0; i < list.playback_count; ++i)
    {
        if(requested_id_ == list.playback[i].name)
        {
            requested_device_id_ = list.playback[i].id;
            has_requested_device_id_ = true;
            return;
        }
    }
    throw audio::exception("Cant open audio playback device: " + requested_id_);
}

auto device_impl::init_device() -> ma_result
{
    auto config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = channels_;
    config.playback.pDeviceID = has_requested_device_id_ ? &requested_device_id_ : nullptr;
    config.sampleRate = sample_rate_;
    config.periodSizeInFrames = period_frames_;
    config.dataCallback = &device_impl::on_data;
    config.notificationCallback = &device_impl::on_notification;
    config.pUserData = this;
    // The engine writes every frame and clips nothing, as OpenAL does on a float output.
    config.noPreSilencedOutputBuffer = MA_TRUE;
    config.noClip = MA_TRUE;
    config.aaudio.usage = ma_aaudio_usage_game;
    auto result = ma_device_init(&context_, &config, &device_);
    if(result != MA_SUCCESS)
    {
        return result;
    }
    // Surround past 7.1 mixes down instead: the panner stops there.
    if(device_.playback.channels > max_output_channels)
    {
        ma_device_uninit(&device_);
        config.playback.channels = max_output_channels;
        result = ma_device_init(&context_, &config, &device_);
    }
    return result;
}

void device_impl::read_device_name()
{
    char name[MA_MAX_DEVICE_NAME_LENGTH + 1] = {};
    size_t length = 0;
    if(ma_device_get_name(&device_, ma_device_type_playback, name, sizeof(name), &length) == MA_SUCCESS)
    {
        device_id_ = name;
    }
}

void device_impl::init_engine(const device_config& config)
{
    auto engine_config = ma_engine_config_init();
    engine_config.listenerCount = 1;
    engine_config.noAutoStart = MA_TRUE;
    engine_config.pitchResampling.algorithm = ma_resample_algorithm_custom;
    engine_config.pitchResampling.pBackendVTable = get_cubic_resampler();
    if(is_offline_)
    {
        engine_config.noDevice = MA_TRUE;
        engine_config.channels = config.offline_channels;
        engine_config.sampleRate = config.offline_sample_rate;
        engine_config.periodSizeInFrames = offline_period_frames;
    }
    else
    {
        engine_config.pContext = &context_;
        engine_config.pDevice = &device_;
    }
    check_result(ma_engine_init(&engine_config, &engine_), "Cant start the audio mixer");
    has_engine_ = true;
    channels_ = ma_engine_get_channels(&engine_);
    sample_rate_ = ma_engine_get_sample_rate(&engine_);
    period_frames_ = ma_node_graph_get_processing_size_in_frames(ma_engine_get_node_graph(&engine_));
    if(!is_offline_)
    {
        check_result(ma_engine_start(&engine_), "Cant start the audio device");
    }
}

void device_impl::on_data(ma_device* device, void* output, const void* /*input*/, ma_uint32 frames)
{
    auto* self = static_cast<device_impl*>(device->pUserData);
    ma_engine_read_pcm_frames(&self->engine_, output, frames, nullptr);
}

void device_impl::on_notification(const ma_device_notification* notification)
{
    auto* self = static_cast<device_impl*>(notification->pDevice->pUserData);
    switch(notification->type)
    {
        case ma_device_notification_type_stopped:
            if(!self->is_stopping_.load())
            {
                self->is_connected_.store(false);
            }
            break;
        case ma_device_notification_type_started:
        case ma_device_notification_type_rerouted:
            self->is_connected_.store(true);
            break;
        default:
            break;
    }
}

auto device_impl::get_backend() const -> backend_type
{
    return backend_type::miniaudio;
}

void device_impl::enable()
{
    // miniaudio has no current context to set.
}

void device_impl::disable()
{
    // miniaudio has no current context to clear.
}

auto device_impl::is_valid() const -> bool
{
    return has_engine_;
}

auto device_impl::pause() -> bool
{
    if(is_paused_)
    {
        return true;
    }
    if(has_device_)
    {
        is_stopping_.store(true);
        const auto result = ma_device_stop(&device_);
        is_stopping_.store(false);
        if(result != MA_SUCCESS)
        {
            return false;
        }
    }
    is_paused_ = true;
    return true;
}

void device_impl::resume()
{
    if(!is_paused_)
    {
        return;
    }
    if(has_device_)
    {
        ma_device_start(&device_);
    }
    is_paused_ = false;
}

auto device_impl::is_paused() const -> bool
{
    return is_paused_;
}

auto device_impl::is_connected() const -> bool
{
    return is_connected_.load();
}

auto device_impl::holds_sources_on_disconnect() const -> bool
{
    // Nothing reads a source while its device is away, so each simply waits.
    return true;
}

auto device_impl::reconnect() -> bool
{
    if(is_offline_)
    {
        return true;
    }
    // The node graph stays, so the new device has to keep to its channels and rate. miniaudio
    // converts when the hardware differs, and a sound never notices the device changed.
    is_stopping_.store(true);
    if(has_device_)
    {
        ma_device_uninit(&device_);
        has_device_ = false;
    }
    const auto result = init_device();
    is_stopping_.store(false);
    if(result != MA_SUCCESS)
    {
        return false;
    }
    has_device_ = true;
    if(!is_paused_ && ma_device_start(&device_) != MA_SUCCESS)
    {
        return false;
    }
    is_connected_.store(true);
    read_device_name();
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
        std::fill_n(output, frames * channels_, 0.0f);
        return true;
    }
    return ma_engine_read_pcm_frames(&engine_, output, frames, nullptr) == MA_SUCCESS;
}

auto device_impl::get_sample_rate() const -> std::uint32_t
{
    return sample_rate_;
}

auto device_impl::get_channels() const -> std::uint32_t
{
    return channels_;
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
    return std::make_unique<source_impl>(*this);
}

auto device_impl::create_listener() -> std::unique_ptr<detail::listener_impl>
{
    return std::make_unique<listener_impl>(*this);
}

auto device_impl::create_effect() -> std::unique_ptr<detail::effect_impl>
{
    return std::make_unique<effect_impl>(*this);
}

auto device_impl::get_engine() -> ma_engine&
{
    return engine_;
}

auto device_impl::get_shared_listener() -> shared_listener&
{
    return listener_;
}

auto device_impl::enumerate_playback_devices() -> std::vector<std::string>
{
    scoped_context context;
    if(!context.is_valid())
    {
        return {};
    }
    const auto list = get_device_list(context.get());
    return get_names(list.playback, list.playback_count);
}

auto device_impl::enumerate_capture_devices() -> std::vector<std::string>
{
    scoped_context context;
    if(!context.is_valid())
    {
        return {};
    }
    const auto list = get_device_list(context.get());
    return get_names(list.capture, list.capture_count);
}

auto device_impl::default_playback_device() -> std::string
{
    scoped_context context;
    if(!context.is_valid())
    {
        return {};
    }
    const auto list = get_device_list(context.get());
    return get_default_name(list.playback, list.playback_count);
}

auto device_impl::default_capture_device() -> std::string
{
    scoped_context context;
    if(!context.is_valid())
    {
        return {};
    }
    const auto list = get_device_list(context.get());
    return get_default_name(list.capture, list.capture_count);
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
