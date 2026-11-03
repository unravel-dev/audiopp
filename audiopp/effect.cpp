#include "effect.h"
#include "impl/device_impl.h"
#include "impl/effect_impl.h"

#include <algorithm>

namespace audio
{

effect::effect()
    : impl_(detail::get_active_device().create_effect())
{
}

effect::effect(const reverb_settings& settings)
    : effect()
{
    set(settings);
}

effect::effect(const echo_settings& settings)
    : effect()
{
    set(settings);
}

effect::effect(const chorus_settings& settings)
    : effect()
{
    set(settings);
}

effect::effect(const flanger_settings& settings)
    : effect()
{
    set(settings);
}

effect::effect(const distortion_settings& settings)
    : effect()
{
    set(settings);
}

effect::effect(const ring_modulator_settings& settings)
    : effect()
{
    set(settings);
}

effect::effect(const equalizer_settings& settings)
    : effect()
{
    set(settings);
}

effect::~effect() = default;
effect::effect(effect&& rhs) noexcept = default;
effect& effect::operator=(effect&& rhs) noexcept = default;

void effect::set(const reverb_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

void effect::set(const echo_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

void effect::set(const chorus_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

void effect::set(const flanger_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

void effect::set(const distortion_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

void effect::set(const ring_modulator_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

void effect::set(const equalizer_settings& settings)
{
    if(impl_)
    {
        impl_->set(settings);
    }
}

auto effect::get_type() const -> effect_type
{
    return impl_ ? impl_->get_type() : effect_type::none;
}

void effect::set_gain(float gain)
{
    if(impl_)
    {
        impl_->set_gain(std::min(std::max(gain, 0.0f), 1.0f));
    }
}

auto effect::get_gain() const -> float
{
    return impl_ ? impl_->get_gain() : 0.0f;
}

auto effect::is_valid() const -> bool
{
    return impl_ && impl_->is_valid();
}

} // namespace audio
