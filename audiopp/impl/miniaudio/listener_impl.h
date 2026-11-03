#pragma once
#include "../listener_impl.h"
#include "device_impl.h"

namespace audio
{
namespace detail
{
namespace miniaudio
{
class listener_impl final : public detail::listener_impl
{
public:
    explicit listener_impl(device_impl& device);

    void set_volume(float volume) override;
    void set_position(const float3& position) override;
    void set_velocity(const float3& velocity) override;
    void set_orientation(const float3& direction, const float3& up) override;

private:
    device_impl& device_;
};
} // namespace miniaudio
} // namespace detail
} // namespace audio
