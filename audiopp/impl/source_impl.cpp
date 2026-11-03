#include "source_impl.h"

#include "effect_impl.h"

#include <algorithm>

namespace audio
{
namespace detail
{

auto source_impl::add_effect(effect_impl& effect, const effect_send& send) -> bool
{
    const auto is_same = [&effect](const send_slot& slot) { return slot.effect == &effect; };
    auto slot = std::find_if(sends_.begin(), sends_.end(), is_same);
    const bool is_new = slot == sends_.end();
    if(is_new)
    {
        slot = std::find_if(sends_.begin(), sends_.end(), [](const send_slot& free_slot) { return free_slot.effect == nullptr; });
        if(slot == sends_.end())
        {
            return false;
        }
        slot->effect = &effect;
        effect.sources_.push_back(this);
    }
    slot->settings = send;
    apply_effect_send(std::size_t(slot - sends_.begin()), &effect, send);
    return true;
}

void source_impl::remove_effect(effect_impl& effect)
{
    for(std::size_t i = 0; i < sends_.size(); ++i)
    {
        if(sends_[i].effect == &effect)
        {
            clear_send(i);
        }
    }
}

auto source_impl::has_effect(const effect_impl& effect) const -> bool
{
    return std::any_of(sends_.begin(), sends_.end(), [&effect](const send_slot& slot) { return slot.effect == &effect; });
}

void source_impl::remove_all_effects()
{
    for(std::size_t i = 0; i < sends_.size(); ++i)
    {
        if(sends_[i].effect != nullptr)
        {
            clear_send(i);
        }
    }
}

void source_impl::clear_send(std::size_t index)
{
    auto& sources = sends_[index].effect->sources_;
    sources.erase(std::remove(sources.begin(), sources.end(), this), sources.end());
    sends_[index] = send_slot{};
    apply_effect_send(index, nullptr, sends_[index].settings);
}

void effect_impl::detach_from_all_sources()
{
    // Each removal takes the source out of sources_, so this works on a copy.
    const auto sources = sources_;
    for(auto* source : sources)
    {
        source->remove_effect(*this);
    }
}

} // namespace detail
} // namespace audio
