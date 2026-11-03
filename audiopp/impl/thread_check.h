#pragma once

#include <thread>

namespace audio
{
namespace detail
{

//-----------------------------------------------------------------------------
/// Audio calls belong to the thread that opened the device, on every backend,
/// so code that works on one cannot start throwing on another.
//-----------------------------------------------------------------------------
void set_context_thread(const std::thread::id& id) noexcept;
auto has_context_thread() noexcept -> bool;

//-----------------------------------------------------------------------------
/// Throws audio::exception when no device is open or this thread did not open it.
//-----------------------------------------------------------------------------
void check_context_thread();

} // namespace detail
} // namespace audio
