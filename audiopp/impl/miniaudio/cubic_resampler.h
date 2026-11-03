#pragma once

#include <miniaudio.h>

namespace audio
{
namespace detail
{
namespace miniaudio
{

//-----------------------------------------------------------------------------
/// A resampler that reads each output sample off a cubic curve through the four
/// nearest input samples. It is what ma_sound plays a sound's rate and pitch
/// through: miniaudio's own is a straight line, whose images of a tone are 10 dB
/// louder on bright sounds, and its low-pass filter can go unstable when pitched.
//-----------------------------------------------------------------------------
auto get_cubic_resampler() -> ma_resampling_backend_vtable*;

} // namespace miniaudio
} // namespace detail
} // namespace audio
