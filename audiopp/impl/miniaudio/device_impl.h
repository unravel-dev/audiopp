#pragma once

#include "../../device.h"
#include "../device_impl.h"
#include "shared_state.h"

#include <miniaudio.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace audio
{
namespace detail
{
namespace miniaudio
{

//-----------------------------------------------------------------------------
/// The device, and the engine that mixes on it. The engine takes its node graph
/// and ma_sound from miniaudio; every sound's panning is voice_node's.
//-----------------------------------------------------------------------------
class device_impl final : public detail::device_impl
{
public:
    explicit device_impl(const device_config& config);
    ~device_impl() override;

    auto get_backend() const -> backend_type override;

    void enable() override;
    void disable() override;

    auto is_valid() const -> bool override;

    auto pause() -> bool override;
    void resume() override;
    auto is_paused() const -> bool override;

    auto is_connected() const -> bool override;
    auto holds_sources_on_disconnect() const -> bool override;
    auto reconnect() -> bool override;

    auto render(float* output, std::size_t frames) -> bool override;
    auto get_sample_rate() const -> std::uint32_t override;
    auto get_channels() const -> std::uint32_t override;

    auto get_device_id() const -> const std::string& override;
    auto get_version() const -> const std::string& override;
    auto get_vendor() const -> const std::string& override;
    auto get_extensions() const -> const std::string& override;

    auto create_source() -> std::unique_ptr<detail::source_impl> override;
    auto create_listener() -> std::unique_ptr<detail::listener_impl> override;
    auto create_effect() -> std::unique_ptr<detail::effect_impl> override;

    auto get_engine() -> ma_engine&;
    auto get_shared_listener() -> shared_listener&;

    static auto enumerate_playback_devices() -> std::vector<std::string>;
    static auto enumerate_capture_devices() -> std::vector<std::string>;
    static auto default_playback_device() -> std::string;
    static auto default_capture_device() -> std::string;

private:
    static void on_data(ma_device* device, void* output, const void* input, ma_uint32 frames);
    static void on_notification(const ma_device_notification* notification);

    void open_context(bool is_null);
    auto init_device() -> ma_result;
    void read_device_name();
    void init_engine(const device_config& config);

    ma_context context_{};
    ma_device device_{};
    ma_engine engine_{};
    bool has_context_{false};
    bool has_device_{false};
    bool has_engine_{false};
    bool is_offline_{false};
    bool is_paused_{false};

    /// False from when the device stopped by itself until it runs again.
    std::atomic<bool> is_connected_{true};
    /// True around the stops this class asks for, which are not a lost device.
    std::atomic<bool> is_stopping_{false};

    /// What the device was opened for; empty for the system's default device.
    std::string requested_id_;
    ma_device_id requested_device_id_{};
    bool has_requested_device_id_{false};
    /// What a new device has to keep to, once the engine's node graph exists.
    std::uint32_t channels_{0};
    std::uint32_t sample_rate_{0};
    std::uint32_t period_frames_{0};

    std::string device_id_;
    std::string version_;
    std::string vendor_;
    std::string extensions_;

    shared_listener listener_{};
};
} // namespace miniaudio
} // namespace detail
} // namespace audio
