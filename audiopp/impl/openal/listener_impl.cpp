#include "listener_impl.h"
#include "check.h"
#include "frame.h"
#include <al.h>

namespace audio
{
namespace detail
{
namespace openal
{
void listener_impl::set_volume(float volume)
{
    al_check(alListenerf(AL_GAIN, volume));
}

void listener_impl::set_position(const float3& position)
{
    const float3 mirrored = to_openal_frame(position);
    al_check(alListenerfv(AL_POSITION, mirrored.data()));
}

void listener_impl::set_velocity(const float3& velocity)
{
    const float3 mirrored = to_openal_frame(velocity);
    al_check(alListenerfv(AL_VELOCITY, mirrored.data()));
}

void listener_impl::set_orientation(const float3& direction, const float3& up)
{
    // orientation { norm(at), norm(up) };
    const float3 at = to_openal_frame(direction);
    const float3 top = to_openal_frame(up);
    float orientation6[] = {at[0], at[1], at[2], top[0], top[1], top[2]};
    al_check(alListenerfv(AL_ORIENTATION, orientation6));
}
} // namespace openal
} // namespace detail
} // namespace audio
