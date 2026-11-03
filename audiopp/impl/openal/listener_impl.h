#pragma once
#include "../listener_impl.h"

namespace audio
{
namespace detail
{
namespace openal
{
class listener_impl final : public detail::listener_impl
{
public:
    void set_volume(float volume) override;
    void set_position(const float3& position) override;
    void set_velocity(const float3& velocity) override;
    void set_orientation(const float3& direction, const float3& up) override;
};
} // namespace openal
} // namespace detail
} // namespace audio
