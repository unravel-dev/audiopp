#include "listener_impl.h"

#include "../thread_check.h"
#include "spatial.h"

namespace audio
{
namespace detail
{
namespace miniaudio
{

listener_impl::listener_impl(device_impl& device)
    : device_(device)
{
}

void listener_impl::set_volume(float volume)
{
    check_context_thread();
    ma_engine_set_volume(&device_.get_engine(), volume);
}

void listener_impl::set_position(const float3& position)
{
    check_context_thread();
    device_.get_shared_listener().position.store(position);
}

void listener_impl::set_velocity(const float3& velocity)
{
    check_context_thread();
    device_.get_shared_listener().velocity.store(velocity);
}

void listener_impl::set_orientation(const float3& direction, const float3& up)
{
    check_context_thread();
    const float3 forward = normalized(direction, {{0.0f, 0.0f, 1.0f}});
    const float3 unit_up = normalized(up, {{0.0f, 1.0f, 0.0f}});
    auto& listener = device_.get_shared_listener();
    // Left-handed: up across forward points right.
    listener.right.store(normalized(cross(unit_up, forward), {{1.0f, 0.0f, 0.0f}}));
    listener.up.store(unit_up);
    listener.back.store({{-forward[0], -forward[1], -forward[2]}});
}

} // namespace miniaudio
} // namespace detail
} // namespace audio
