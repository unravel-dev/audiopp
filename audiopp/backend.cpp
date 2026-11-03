#include "backend.h"

namespace audio
{

namespace
{
constexpr const char* OPENAL_NAME = "openal";
constexpr const char* MINIAUDIO_NAME = "miniaudio";
} // namespace

auto is_backend_available(backend_type backend) -> bool
{
    switch(backend)
    {
#if AUDIOPP_HAS_OPENAL
        case backend_type::openal:
            return true;
#endif
#if AUDIOPP_HAS_MINIAUDIO
        case backend_type::miniaudio:
            return true;
#endif
        default:
            return false;
    }
}

auto get_available_backends() -> std::vector<backend_type>
{
    std::vector<backend_type> backends;
#if AUDIOPP_HAS_OPENAL
    backends.push_back(backend_type::openal);
#endif
#if AUDIOPP_HAS_MINIAUDIO
    backends.push_back(backend_type::miniaudio);
#endif
    return backends;
}

auto get_default_backend() -> backend_type
{
    return backend_type::AUDIOPP_DEFAULT_BACKEND;
}

auto get_backend_name(backend_type backend) -> const char*
{
    return backend == backend_type::openal ? OPENAL_NAME : MINIAUDIO_NAME;
}

auto find_backend(const std::string& name, backend_type& backend) -> bool
{
    if(name == OPENAL_NAME)
    {
        backend = backend_type::openal;
        return true;
    }
    if(name == MINIAUDIO_NAME)
    {
        backend = backend_type::miniaudio;
        return true;
    }
    return false;
}

} // namespace audio
