#include "effect_impl.h"

#include "../../exception.h"
#include "check.h"
#include "efx_functions.h"

#include <efx.h>

#include <algorithm>
#include <string>

namespace audio
{
namespace detail
{
namespace openal
{

namespace
{
template <typename T>
void load_function(T& function, const char* name)
{
    function = reinterpret_cast<T>(alGetProcAddress(name));
    if(function == nullptr)
    {
        throw audio::exception(std::string("This OpenAL has no effects: ") + name + " is missing.");
    }
}

auto clamp(float value, float low, float high) -> float
{
    return std::min(std::max(value, low), high);
}

auto clamp(int value, int low, int high) -> int
{
    return std::min(std::max(value, low), high);
}

auto get_modulation_waveform(effect_waveform waveform) -> int
{
    return waveform == effect_waveform::sinusoid ? AL_CHORUS_WAVEFORM_SINUSOID : AL_CHORUS_WAVEFORM_TRIANGLE;
}

auto get_ring_modulator_waveform(effect_waveform waveform) -> int
{
    switch(waveform)
    {
        case effect_waveform::sawtooth:
            return AL_RING_MODULATOR_SAWTOOTH;
        case effect_waveform::square:
            return AL_RING_MODULATOR_SQUARE;
        default:
            return AL_RING_MODULATOR_SINUSOID;
    }
}
} // namespace

auto get_efx_functions() -> const efx_functions&
{
    static const efx_functions functions = []()
    {
        efx_functions loaded;
        load_function(loaded.alGenEffects, "alGenEffects");
        load_function(loaded.alDeleteEffects, "alDeleteEffects");
        load_function(loaded.alEffecti, "alEffecti");
        load_function(loaded.alEffectf, "alEffectf");
        load_function(loaded.alGenFilters, "alGenFilters");
        load_function(loaded.alDeleteFilters, "alDeleteFilters");
        load_function(loaded.alFilteri, "alFilteri");
        load_function(loaded.alFilterf, "alFilterf");
        load_function(loaded.alGenAuxiliaryEffectSlots, "alGenAuxiliaryEffectSlots");
        load_function(loaded.alDeleteAuxiliaryEffectSlots, "alDeleteAuxiliaryEffectSlots");
        load_function(loaded.alAuxiliaryEffectSloti, "alAuxiliaryEffectSloti");
        load_function(loaded.alAuxiliaryEffectSlotf, "alAuxiliaryEffectSlotf");
        return loaded;
    }();
    return functions;
}

effect_impl::effect_impl()
{
    const auto& efx = get_efx_functions();
    al_check(efx.alGenEffects(1, &effect_id_));
    al_check(efx.alGenAuxiliaryEffectSlots(1, &slot_id_));
    if(effect_id_ == 0 || slot_id_ == 0)
    {
        throw audio::exception("Cannot create an audio effect.");
    }
}

effect_impl::~effect_impl()
{
    detach_from_all_sources();
    const auto& efx = get_efx_functions();
    al_check(efx.alDeleteAuxiliaryEffectSlots(1, &slot_id_));
    al_check(efx.alDeleteEffects(1, &effect_id_));
}

void effect_impl::set_gain(float gain)
{
    gain_ = gain;
    al_check(get_efx_functions().alAuxiliaryEffectSlotf(slot_id_, AL_EFFECTSLOT_GAIN, gain));
}

auto effect_impl::get_gain() const -> float
{
    return gain_;
}

auto effect_impl::is_valid() const -> bool
{
    return effect_id_ != 0 && slot_id_ != 0;
}

auto effect_impl::get_slot() const -> ALuint
{
    return slot_id_;
}

void effect_impl::begin(effect_type type, ALenum al_type)
{
    set_type(type);
    al_check(get_efx_functions().alEffecti(effect_id_, AL_EFFECT_TYPE, al_type));
}

void effect_impl::set_value(ALenum parameter, float value)
{
    al_check(get_efx_functions().alEffectf(effect_id_, parameter, value));
}

void effect_impl::set_value(ALenum parameter, int value)
{
    al_check(get_efx_functions().alEffecti(effect_id_, parameter, value));
}

void effect_impl::load_into_slot()
{
    al_check(get_efx_functions().alAuxiliaryEffectSloti(slot_id_, AL_EFFECTSLOT_EFFECT, ALint(effect_id_)));
}

void effect_impl::set(const reverb_settings& settings)
{
    begin(effect_type::reverb, AL_EFFECT_REVERB);
    set_value(AL_REVERB_DENSITY, clamp(settings.density, AL_REVERB_MIN_DENSITY, AL_REVERB_MAX_DENSITY));
    set_value(AL_REVERB_DIFFUSION, clamp(settings.diffusion, AL_REVERB_MIN_DIFFUSION, AL_REVERB_MAX_DIFFUSION));
    set_value(AL_REVERB_GAIN, clamp(settings.gain, AL_REVERB_MIN_GAIN, AL_REVERB_MAX_GAIN));
    set_value(AL_REVERB_GAINHF, clamp(settings.gain_high, AL_REVERB_MIN_GAINHF, AL_REVERB_MAX_GAINHF));
    set_value(AL_REVERB_DECAY_TIME, clamp(settings.decay_time, AL_REVERB_MIN_DECAY_TIME, AL_REVERB_MAX_DECAY_TIME));
    set_value(AL_REVERB_DECAY_HFRATIO, clamp(settings.decay_high_ratio, AL_REVERB_MIN_DECAY_HFRATIO, AL_REVERB_MAX_DECAY_HFRATIO));
    set_value(AL_REVERB_REFLECTIONS_GAIN, clamp(settings.reflections_gain, AL_REVERB_MIN_REFLECTIONS_GAIN, AL_REVERB_MAX_REFLECTIONS_GAIN));
    set_value(AL_REVERB_REFLECTIONS_DELAY, clamp(settings.reflections_delay, AL_REVERB_MIN_REFLECTIONS_DELAY, AL_REVERB_MAX_REFLECTIONS_DELAY));
    set_value(AL_REVERB_LATE_REVERB_GAIN, clamp(settings.late_gain, AL_REVERB_MIN_LATE_REVERB_GAIN, AL_REVERB_MAX_LATE_REVERB_GAIN));
    set_value(AL_REVERB_LATE_REVERB_DELAY, clamp(settings.late_delay, AL_REVERB_MIN_LATE_REVERB_DELAY, AL_REVERB_MAX_LATE_REVERB_DELAY));
    load_into_slot();
}

void effect_impl::set(const echo_settings& settings)
{
    begin(effect_type::echo, AL_EFFECT_ECHO);
    set_value(AL_ECHO_DELAY, clamp(settings.delay, AL_ECHO_MIN_DELAY, AL_ECHO_MAX_DELAY));
    set_value(AL_ECHO_LRDELAY, clamp(settings.second_delay, AL_ECHO_MIN_LRDELAY, AL_ECHO_MAX_LRDELAY));
    set_value(AL_ECHO_DAMPING, clamp(settings.damping, AL_ECHO_MIN_DAMPING, AL_ECHO_MAX_DAMPING));
    set_value(AL_ECHO_FEEDBACK, clamp(settings.feedback, AL_ECHO_MIN_FEEDBACK, AL_ECHO_MAX_FEEDBACK));
    set_value(AL_ECHO_SPREAD, clamp(settings.spread, AL_ECHO_MIN_SPREAD, AL_ECHO_MAX_SPREAD));
    load_into_slot();
}

void effect_impl::set(const chorus_settings& settings)
{
    begin(effect_type::chorus, AL_EFFECT_CHORUS);
    set_value(AL_CHORUS_WAVEFORM, get_modulation_waveform(settings.waveform));
    set_value(AL_CHORUS_PHASE, clamp(settings.phase, AL_CHORUS_MIN_PHASE, AL_CHORUS_MAX_PHASE));
    set_value(AL_CHORUS_RATE, clamp(settings.rate, AL_CHORUS_MIN_RATE, AL_CHORUS_MAX_RATE));
    set_value(AL_CHORUS_DEPTH, clamp(settings.depth, AL_CHORUS_MIN_DEPTH, AL_CHORUS_MAX_DEPTH));
    set_value(AL_CHORUS_FEEDBACK, clamp(settings.feedback, AL_CHORUS_MIN_FEEDBACK, AL_CHORUS_MAX_FEEDBACK));
    set_value(AL_CHORUS_DELAY, clamp(settings.delay, AL_CHORUS_MIN_DELAY, AL_CHORUS_MAX_DELAY));
    load_into_slot();
}

void effect_impl::set(const flanger_settings& settings)
{
    begin(effect_type::flanger, AL_EFFECT_FLANGER);
    set_value(AL_FLANGER_WAVEFORM, get_modulation_waveform(settings.waveform));
    set_value(AL_FLANGER_PHASE, clamp(settings.phase, AL_FLANGER_MIN_PHASE, AL_FLANGER_MAX_PHASE));
    set_value(AL_FLANGER_RATE, clamp(settings.rate, AL_FLANGER_MIN_RATE, AL_FLANGER_MAX_RATE));
    set_value(AL_FLANGER_DEPTH, clamp(settings.depth, AL_FLANGER_MIN_DEPTH, AL_FLANGER_MAX_DEPTH));
    set_value(AL_FLANGER_FEEDBACK, clamp(settings.feedback, AL_FLANGER_MIN_FEEDBACK, AL_FLANGER_MAX_FEEDBACK));
    set_value(AL_FLANGER_DELAY, clamp(settings.delay, AL_FLANGER_MIN_DELAY, AL_FLANGER_MAX_DELAY));
    load_into_slot();
}

void effect_impl::set(const distortion_settings& settings)
{
    begin(effect_type::distortion, AL_EFFECT_DISTORTION);
    set_value(AL_DISTORTION_EDGE, clamp(settings.edge, AL_DISTORTION_MIN_EDGE, AL_DISTORTION_MAX_EDGE));
    set_value(AL_DISTORTION_GAIN, clamp(settings.gain, AL_DISTORTION_MIN_GAIN, AL_DISTORTION_MAX_GAIN));
    set_value(AL_DISTORTION_LOWPASS_CUTOFF, clamp(settings.lowpass_cutoff, AL_DISTORTION_MIN_LOWPASS_CUTOFF, AL_DISTORTION_MAX_LOWPASS_CUTOFF));
    set_value(AL_DISTORTION_EQCENTER, clamp(settings.band_center, AL_DISTORTION_MIN_EQCENTER, AL_DISTORTION_MAX_EQCENTER));
    set_value(AL_DISTORTION_EQBANDWIDTH, clamp(settings.band_width, AL_DISTORTION_MIN_EQBANDWIDTH, AL_DISTORTION_MAX_EQBANDWIDTH));
    load_into_slot();
}

void effect_impl::set(const ring_modulator_settings& settings)
{
    begin(effect_type::ring_modulator, AL_EFFECT_RING_MODULATOR);
    set_value(AL_RING_MODULATOR_FREQUENCY, clamp(settings.frequency, AL_RING_MODULATOR_MIN_FREQUENCY, AL_RING_MODULATOR_MAX_FREQUENCY));
    set_value(AL_RING_MODULATOR_HIGHPASS_CUTOFF, clamp(settings.highpass_cutoff, AL_RING_MODULATOR_MIN_HIGHPASS_CUTOFF, AL_RING_MODULATOR_MAX_HIGHPASS_CUTOFF));
    set_value(AL_RING_MODULATOR_WAVEFORM, get_ring_modulator_waveform(settings.waveform));
    load_into_slot();
}

void effect_impl::set(const equalizer_settings& settings)
{
    begin(effect_type::equalizer, AL_EFFECT_EQUALIZER);
    set_value(AL_EQUALIZER_LOW_GAIN, clamp(settings.low_gain, AL_EQUALIZER_MIN_LOW_GAIN, AL_EQUALIZER_MAX_LOW_GAIN));
    set_value(AL_EQUALIZER_LOW_CUTOFF, clamp(settings.low_cutoff, AL_EQUALIZER_MIN_LOW_CUTOFF, AL_EQUALIZER_MAX_LOW_CUTOFF));
    set_value(AL_EQUALIZER_MID1_GAIN, clamp(settings.mid1_gain, AL_EQUALIZER_MIN_MID1_GAIN, AL_EQUALIZER_MAX_MID1_GAIN));
    set_value(AL_EQUALIZER_MID1_CENTER, clamp(settings.mid1_center, AL_EQUALIZER_MIN_MID1_CENTER, AL_EQUALIZER_MAX_MID1_CENTER));
    set_value(AL_EQUALIZER_MID1_WIDTH, clamp(settings.mid1_width, AL_EQUALIZER_MIN_MID1_WIDTH, AL_EQUALIZER_MAX_MID1_WIDTH));
    set_value(AL_EQUALIZER_MID2_GAIN, clamp(settings.mid2_gain, AL_EQUALIZER_MIN_MID2_GAIN, AL_EQUALIZER_MAX_MID2_GAIN));
    set_value(AL_EQUALIZER_MID2_CENTER, clamp(settings.mid2_center, AL_EQUALIZER_MIN_MID2_CENTER, AL_EQUALIZER_MAX_MID2_CENTER));
    set_value(AL_EQUALIZER_MID2_WIDTH, clamp(settings.mid2_width, AL_EQUALIZER_MIN_MID2_WIDTH, AL_EQUALIZER_MAX_MID2_WIDTH));
    set_value(AL_EQUALIZER_HIGH_GAIN, clamp(settings.high_gain, AL_EQUALIZER_MIN_HIGH_GAIN, AL_EQUALIZER_MAX_HIGH_GAIN));
    set_value(AL_EQUALIZER_HIGH_CUTOFF, clamp(settings.high_cutoff, AL_EQUALIZER_MIN_HIGH_CUTOFF, AL_EQUALIZER_MAX_HIGH_CUTOFF));
    load_into_slot();
}

} // namespace openal
} // namespace detail
} // namespace audio
