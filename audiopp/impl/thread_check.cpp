#include "thread_check.h"

#include "../exception.h"

namespace audio
{
namespace detail
{

namespace
{
auto get_context_thread_id() noexcept -> std::thread::id&
{
    static std::thread::id id{};
    return id;
}
} // namespace

void set_context_thread(const std::thread::id& id) noexcept
{
    get_context_thread_id() = id;
}

auto has_context_thread() noexcept -> bool
{
    return std::thread::id{} != get_context_thread_id();
}

void check_context_thread()
{
    if(!has_context_thread())
    {
        throw audio::exception("Audio call with no audio device open.");
    }

    if(std::this_thread::get_id() != get_context_thread_id())
    {
        throw audio::exception("Audio call from a different thread than the one that opened the audio device.");
    }
}

} // namespace detail
} // namespace audio
