#pragma once

#include "../effect_impl.h"

#include <al.h>

namespace audio
{
namespace detail
{
namespace openal
{

//-----------------------------------------------------------------------------
/// An effect object loaded into an auxiliary effect slot, which sources send to.
//-----------------------------------------------------------------------------
class effect_impl final : public detail::effect_impl
{
public:
    effect_impl();
    ~effect_impl() override;

    void set(const reverb_settings& settings) override;
    void set(const echo_settings& settings) override;
    void set(const chorus_settings& settings) override;
    void set(const flanger_settings& settings) override;
    void set(const distortion_settings& settings) override;
    void set(const ring_modulator_settings& settings) override;
    void set(const equalizer_settings& settings) override;

    void set_gain(float gain) override;
    auto get_gain() const -> float override;
    auto is_valid() const -> bool override;

    auto get_slot() const -> ALuint;

private:
    void begin(effect_type type, ALenum al_type);
    void set_value(ALenum parameter, float value);
    void set_value(ALenum parameter, int value);
    /// The slot copies the effect, so every change is loaded into it again.
    void load_into_slot();

    ALuint effect_id_{};
    ALuint slot_id_{};
    float gain_{1.0f};
};
} // namespace openal
} // namespace detail
} // namespace audio
