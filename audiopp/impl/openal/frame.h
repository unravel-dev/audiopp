#pragma once

#include "../../types.h"

namespace audio
{
namespace detail
{
namespace openal
{

/// This library is left-handed, with z pointing forward, and OpenAL is right-handed, with z pointing
/// back. Mirroring z takes one to the other: what is in front stays in front, and right stays right.
inline auto to_openal_frame(const float3& value) -> float3
{
    return {{value[0], value[1], -value[2]}};
}

} // namespace openal
} // namespace detail
} // namespace audio
