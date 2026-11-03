#pragma once

#include <al.h>
#include <efx.h>

namespace audio
{
namespace detail
{
namespace openal
{

//-----------------------------------------------------------------------------
/// The effects extension's entry points, which OpenAL hands out at run time.
//-----------------------------------------------------------------------------
struct efx_functions
{
    LPALGENEFFECTS alGenEffects{};
    LPALDELETEEFFECTS alDeleteEffects{};
    LPALEFFECTI alEffecti{};
    LPALEFFECTF alEffectf{};
    LPALGENFILTERS alGenFilters{};
    LPALDELETEFILTERS alDeleteFilters{};
    LPALFILTERI alFilteri{};
    LPALFILTERF alFilterf{};
    LPALGENAUXILIARYEFFECTSLOTS alGenAuxiliaryEffectSlots{};
    LPALDELETEAUXILIARYEFFECTSLOTS alDeleteAuxiliaryEffectSlots{};
    LPALAUXILIARYEFFECTSLOTI alAuxiliaryEffectSloti{};
    LPALAUXILIARYEFFECTSLOTF alAuxiliaryEffectSlotf{};
};

//-----------------------------------------------------------------------------
/// Gets the entry points, loading them the first time. Needs an open device.
//-----------------------------------------------------------------------------
auto get_efx_functions() -> const efx_functions&;

} // namespace openal
} // namespace detail
} // namespace audio
