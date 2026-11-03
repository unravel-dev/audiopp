#pragma once

#include <string>
#include <vector>

namespace audio
{

//-----------------------------------------------------------------------------
/// The library that plays the sound. Every device, source, listener and effect
/// behaves the same on each, and the backends a build holds are chosen with the
/// AUDIOPP_WITH_OPENAL and AUDIOPP_WITH_MINIAUDIO CMake options.
//-----------------------------------------------------------------------------
enum class backend_type
{
    /// OpenAL Soft: HRTF on headphones, LGPL.
    openal,
    /// miniaudio: public domain or MIT-0.
    miniaudio
};

//-----------------------------------------------------------------------------
/// Checks whether this build holds the backend.
//-----------------------------------------------------------------------------
auto is_backend_available(backend_type backend) -> bool;

//-----------------------------------------------------------------------------
/// Gets every backend this build holds.
//-----------------------------------------------------------------------------
auto get_available_backends() -> std::vector<backend_type>;

//-----------------------------------------------------------------------------
/// Gets the backend a device opens with unless it asks for another, which the
/// AUDIOPP_DEFAULT_BACKEND CMake option sets.
//-----------------------------------------------------------------------------
auto get_default_backend() -> backend_type;

//-----------------------------------------------------------------------------
/// Gets the backend's lowercase name: "openal" or "miniaudio".
//-----------------------------------------------------------------------------
auto get_backend_name(backend_type backend) -> const char*;

//-----------------------------------------------------------------------------
/// Finds a backend by its name. Returns false when no backend has that name.
//-----------------------------------------------------------------------------
auto find_backend(const std::string& name, backend_type& backend) -> bool;

} // namespace audio
