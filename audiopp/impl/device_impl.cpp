#include "device_impl.h"

#include "../exception.h"
#include "thread_check.h"

namespace audio
{
namespace detail
{

namespace
{
device_impl* active_device = nullptr;
} // namespace

void set_active_device(device_impl* device) noexcept
{
    active_device = device;
}

auto get_active_device() -> device_impl&
{
    check_context_thread();
    if(active_device == nullptr)
    {
        throw audio::exception("Audio call with no audio device open.");
    }
    return *active_device;
}

} // namespace detail
} // namespace audio
