#pragma once
#include "../types.h"

namespace audio
{
namespace detail
{
//-----------------------------------------------------------------------------
/// What a backend does for audio::listener.
//-----------------------------------------------------------------------------
class listener_impl
{
public:
    virtual ~listener_impl() = default;

    virtual void set_volume(float volume) = 0;
    virtual void set_position(const float3& position) = 0;
    virtual void set_velocity(const float3& velocity) = 0;
    virtual void set_orientation(const float3& direction, const float3& up) = 0;
};
} // namespace detail
} // namespace audio
