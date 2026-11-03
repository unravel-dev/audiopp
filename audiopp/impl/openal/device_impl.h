#pragma once

#include "../../device.h"
#include "../device_impl.h"

#include <memory>
#include <string>
#include <vector>

#include <alc.h>
#include <alext.h>

namespace audio
{
namespace detail
{
namespace openal
{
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

    static auto enumerate_playback_devices() -> std::vector<std::string>;
    static auto enumerate_capture_devices() -> std::vector<std::string>;
    static auto default_playback_device() -> std::string;
    static auto default_capture_device() -> std::string;

private:
    struct deleter
    {
        void operator()(ALCdevice* obj);
        void operator()(ALCcontext* obj);
    };

    void open_output_device(const std::string& id);
    void open_offline_device(const device_config& config);
    void create_context(const ALCint* attributes);

    std::unique_ptr<ALCdevice, deleter> device_;
    std::unique_ptr<ALCcontext, deleter> context_;

    /// What the device was opened for; empty for the system's default device.
    std::string requested_id_;
    std::string device_id_;

    std::string version_;
    std::string vendor_;
    std::string extensions_;

    /// ALC_SOFT_pause_device entry points; null when the device lacks the extension.
    LPALCDEVICEPAUSESOFT pause_device_{};
    LPALCDEVICERESUMESOFT resume_device_{};
    /// The ALC_SOFT_reopen_device entry point; null when the device lacks the extension.
    LPALCREOPENDEVICESOFT reopen_device_{};
    /// The ALC_SOFT_loopback entry point of an offline device.
    LPALCRENDERSAMPLESSOFT render_samples_{};

    std::uint32_t offline_channels_{};
    bool is_offline_{};
    bool is_paused_{};
};
} // namespace openal
} // namespace detail
} // namespace audio
