#pragma once

#include "../../types.h"
#include "../sound_impl.h"

#include <al.h>

#include <cstddef>
#include <vector>

namespace audio
{
namespace detail
{
namespace openal
{
class source_impl;

//-----------------------------------------------------------------------------
/// The OpenAL buffers of one sound. It uploads the sound's samples, whole or a
/// chunk at a time for a stream, and lets them go once they are all uploaded.
//-----------------------------------------------------------------------------
class sound_buffers final : public sound_impl::backend_data
{
public:
    using native_handle_type = ALuint;

    /// The sound's buffers, created the first time they are asked for.
    static auto get(sound_impl& sound) -> sound_buffers&;

    explicit sound_buffers(sound_impl& sound);
    ~sound_buffers() override;

    auto native_handles() const -> const std::vector<native_handle_type>&;
    auto upload_chunk() -> bool;
    auto upload_until(std::size_t desired_size) -> bool;
    auto get_byte_size_for(duration_t desired_duration) const -> std::size_t;

private:
    auto upload_chunk(std::size_t desired_size) -> bool;

    /// non owning: it owns this
    sound_impl& sound_;
    /// created buffer handles
    std::vector<native_handle_type> handles_;
    /// offset into the samples to upload from
    std::size_t data_offset_{0};
};
} // namespace openal
} // namespace detail
} // namespace audio
