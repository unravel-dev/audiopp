#pragma once

#include "../sound_info.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace audio
{
namespace detail
{
class source_impl;

//-----------------------------------------------------------------------------
/// A sound's samples and who plays them. It needs no device: a sound can be made
/// before one opens, and a backend prepares what it needs at the first bind.
//-----------------------------------------------------------------------------
class sound_impl
{
public:
    /// What a backend keeps per sound. A sound bound on one device is not bound on a
    /// later one: a backend may let go of the samples once it has its own copy.
    class backend_data
    {
    public:
        virtual ~backend_data() = default;
    };

    sound_impl(std::vector<std::uint8_t>&& samples, sound_info&& info, bool stream);
    ~sound_impl();

    sound_impl(const sound_impl& rhs) = delete;
    sound_impl& operator=(const sound_impl& rhs) = delete;

    auto is_valid() const -> bool;
    auto is_stream() const -> bool;
    auto get_info() const -> const sound_info&;

    auto get_samples() -> std::vector<std::uint8_t>&;

    auto get_backend_data() const -> backend_data*;
    void set_backend_data(std::unique_ptr<backend_data> data);

    void add_source(source_impl* source);
    void remove_source(source_impl* source);
    auto get_sources() const -> std::vector<source_impl*>;

private:
    void unbind_from_all_sources();

    /// The samples, until a backend no longer needs them.
    std::vector<std::uint8_t> samples_;
    sound_info info_;
    bool is_valid_{};
    bool is_stream_{};

    mutable std::mutex mutex_;
    /// non owning
    std::vector<source_impl*> sources_;

    /// After sources_: every source lets go of it before it goes.
    std::unique_ptr<backend_data> backend_data_;
};
} // namespace detail
} // namespace audio
