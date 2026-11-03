#pragma once

#include "../effect.h"

#include <vector>

namespace audio
{
namespace detail
{
class source_impl;

//-----------------------------------------------------------------------------
/// What a backend does for audio::effect. The base remembers which sources send
/// here, so a backend's destructor only has to call detach_from_all_sources.
//-----------------------------------------------------------------------------
class effect_impl
{
public:
    virtual ~effect_impl() = default;

    effect_impl() = default;
    effect_impl(const effect_impl& rhs) = delete;
    effect_impl& operator=(const effect_impl& rhs) = delete;

    virtual void set(const reverb_settings& settings) = 0;
    virtual void set(const echo_settings& settings) = 0;
    virtual void set(const chorus_settings& settings) = 0;
    virtual void set(const flanger_settings& settings) = 0;
    virtual void set(const distortion_settings& settings) = 0;
    virtual void set(const ring_modulator_settings& settings) = 0;
    virtual void set(const equalizer_settings& settings) = 0;

    virtual void set_gain(float gain) = 0;
    virtual auto get_gain() const -> float = 0;
    virtual auto is_valid() const -> bool = 0;

    auto get_type() const -> effect_type
    {
        return type_;
    }

protected:
    void set_type(effect_type type)
    {
        type_ = type;
    }

    /// Ends every source's send here. A backend calls it first in its destructor.
    void detach_from_all_sources();

private:
    friend class source_impl;

    effect_type type_{effect_type::none};
    /// non owning
    std::vector<source_impl*> sources_;
};
} // namespace detail
} // namespace audio
