#include "test_helpers.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

namespace test
{

namespace
{
using clock_type = std::chrono::steady_clock;

auto to_microseconds(clock_type::duration elapsed) -> double
{
    return std::chrono::duration<double, std::micro>(elapsed).count();
}

/// The memory the process holds right now, in bytes.
auto get_process_memory() -> std::size_t
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
    return counters.WorkingSetSize;
#else
    std::ifstream statm("/proc/self/statm");
    std::size_t total = 0;
    std::size_t resident = 0;
    statm >> total >> resident;
    return resident * std::size_t(sysconf(_SC_PAGESIZE));
#endif
}

struct percentiles
{
    double median{};
    double high{};
    double worst{};
};

auto get_percentiles(std::vector<double> values) -> percentiles
{
    std::sort(values.begin(), values.end());
    if(values.empty())
    {
        return {};
    }
    return {values[values.size() / 2], values[values.size() * 99 / 100], values.back()};
}

/// How much of one core mixing the voices takes, with every voice moving each block as a game moves them.
void bench_mixing(audio::backend_type backend)
{
    using namespace audio;
    constexpr float RENDER_SECONDS = 5.0f;
    constexpr std::size_t BLOCK_FRAMES = 480;
    const std::size_t voice_counts[] = {1, 16, 32, 64, 128};
    const std::uint32_t clip_rates[] = {48000, 22050};
    for(const auto rate : clip_rates)
    {
        for(const auto voices : voice_counts)
        {
            device dev(make_offline_config(backend));
            listener lis;
            face_forward(lis);
            sound snd(make_sine(440.0f, 1.0f, rate));
            std::vector<std::unique_ptr<source>> sources;
            for(std::size_t i = 0; i < voices; ++i)
            {
                sources.push_back(std::make_unique<source>());
                auto& src = *sources.back();
                src.bind(snd);
                src.set_loop(true);
                src.set_distance(1.0f, 50.0f);
                src.set_position({{float(i) * 0.3f - 20.0f, 0.0f, 3.0f + float(i % 7)}});
                src.set_volume(0.1f);
                src.play();
            }
            std::vector<float> buffer(BLOCK_FRAMES * CHANNELS);
            const auto blocks = std::size_t(RENDER_SECONDS * float(SAMPLE_RATE)) / BLOCK_FRAMES;
            clock_type::duration render_time{};
            for(std::size_t block = 0; block < blocks; ++block)
            {
                const auto begin = clock_type::now();
                dev.render(buffer.data(), BLOCK_FRAMES);
                render_time += clock_type::now() - begin;
            }
            const double core_percent = to_microseconds(render_time) / (double(RENDER_SECONDS) * 1e6) * 100.0;
            std::printf("mix %-9s %3zu voices of a %5u Hz clip: %6.2f %% of a core\n", get_backend_name(backend), voices, rate, core_percent);
        }
    }
}

/// What starting and ending a one-shot costs the main thread, with the audio thread mixing other voices.
void bench_one_shots(audio::backend_type backend)
{
    using namespace audio;
    constexpr std::size_t BACKGROUND_VOICES = 32;
    constexpr std::size_t ONE_SHOTS = 3000;
    device dev(make_null_config(backend));
    listener lis;
    face_forward(lis);
    sound snd(make_sine(440.0f, 1.0f, 22050));
    std::vector<std::unique_ptr<source>> background;
    for(std::size_t i = 0; i < BACKGROUND_VOICES; ++i)
    {
        background.push_back(std::make_unique<source>());
        background.back()->bind(snd);
        background.back()->set_loop(true);
        background.back()->set_volume(0.01f);
        background.back()->play();
    }
    std::vector<double> start_times;
    std::vector<double> end_times;
    start_times.reserve(ONE_SHOTS);
    end_times.reserve(ONE_SHOTS);
    for(std::size_t i = 0; i < ONE_SHOTS; ++i)
    {
        const auto begin = clock_type::now();
        auto src = std::make_unique<source>();
        src->set_source_relative(false);
        src->set_volume_rolloff(1.0f);
        src->set_distance(1.0f, 20.0f);
        src->set_position({{1.0f, 0.0f, 2.0f}});
        src->set_pitch(1.0f);
        src->set_loop(false);
        src->set_volume(0.5f);
        src->bind(snd);
        src->play();
        const auto started = clock_type::now();
        src->force_stop();
        src.reset();
        const auto ended = clock_type::now();
        start_times.push_back(to_microseconds(started - begin));
        end_times.push_back(to_microseconds(ended - started));
        // Roughly a game's rate of one-shots, with the audio thread running in between.
        if(i % 16 == 0)
        {
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    }
    const auto start = get_percentiles(start_times);
    const auto end = get_percentiles(end_times);
    std::printf("one-shot %-9s start: median %7.1f us, 99%% %7.1f us, worst %8.1f us\n", get_backend_name(backend), start.median, start.high, start.worst);
    std::printf("one-shot %-9s end:   median %7.1f us, 99%% %7.1f us, worst %8.1f us\n", get_backend_name(backend), end.median, end.high, end.worst);
}

/// What one frame's updates to every voice cost the main thread.
void bench_updates(audio::backend_type backend)
{
    using namespace audio;
    constexpr std::size_t VOICES = 64;
    constexpr std::size_t FRAMES = 2000;
    device dev(make_null_config(backend));
    listener lis;
    face_forward(lis);
    sound snd(make_sine(440.0f, 1.0f, 22050));
    std::vector<std::unique_ptr<source>> sources;
    for(std::size_t i = 0; i < VOICES; ++i)
    {
        sources.push_back(std::make_unique<source>());
        sources.back()->bind(snd);
        sources.back()->set_loop(true);
        sources.back()->set_volume(0.01f);
        sources.back()->play();
    }
    std::vector<double> frame_times;
    frame_times.reserve(FRAMES);
    for(std::size_t frame = 0; frame < FRAMES; ++frame)
    {
        const float time = float(frame) * 0.016f;
        const auto begin = clock_type::now();
        lis.set_position({{std::sin(time), 0.0f, 0.0f}});
        lis.set_orientation({{0.0f, 0.0f, 1.0f}}, {{0.0f, 1.0f, 0.0f}});
        for(auto& src : sources)
        {
            src->set_position({{std::cos(time) * 5.0f, 0.0f, 5.0f}});
            src->set_volume(0.01f);
            src->update(duration_t(0.016));
        }
        frame_times.push_back(to_microseconds(clock_type::now() - begin));
    }
    const auto result = get_percentiles(frame_times);
    std::printf("frame %-9s %zu voices updated: median %7.1f us, 99%% %7.1f us, worst %8.1f us\n", get_backend_name(backend), VOICES, result.median, result.high, result.worst);
}

/// The memory each playing source takes.
void bench_memory(audio::backend_type backend)
{
    using namespace audio;
    constexpr std::size_t VOICES = 200;
    device dev(make_offline_config(backend));
    sound snd(make_sine(440.0f, 1.0f, 22050));
    std::vector<float> buffer(480 * CHANNELS);
    {
        source warm;
        warm.bind(snd);
        warm.play();
        dev.render(buffer.data(), 480);
    }
    const auto before = get_process_memory();
    std::vector<std::unique_ptr<source>> sources;
    for(std::size_t i = 0; i < VOICES; ++i)
    {
        sources.push_back(std::make_unique<source>());
        sources.back()->bind(snd);
        sources.back()->set_loop(true);
        sources.back()->play();
    }
    dev.render(buffer.data(), 480);
    const auto after = get_process_memory();
    std::printf("memory %-9s per playing source: %7.1f KB\n", get_backend_name(backend), double(after > before ? after - before : 0) / double(VOICES) / 1024.0);
}

/// How much of one core an effect takes with sound going through it.
template <typename Settings>
void bench_effect(audio::backend_type backend, const char* name, const Settings& settings)
{
    using namespace audio;
    constexpr float RENDER_SECONDS = 3.0f;
    constexpr std::size_t BLOCK_FRAMES = 480;
    device dev(make_offline_config(backend));
    effect fx(settings);
    sound snd(make_sine(440.0f, 1.0f));
    source src;
    src.bind(snd);
    src.set_loop(true);
    src.add_effect(fx);
    src.play();
    std::vector<float> buffer(BLOCK_FRAMES * CHANNELS);
    const auto blocks = std::size_t(RENDER_SECONDS * float(SAMPLE_RATE)) / BLOCK_FRAMES;
    const auto begin = clock_type::now();
    for(std::size_t block = 0; block < blocks; ++block)
    {
        dev.render(buffer.data(), BLOCK_FRAMES);
    }
    const double core_percent = to_microseconds(clock_type::now() - begin) / (double(RENDER_SECONDS) * 1e6) * 100.0;
    std::printf("effect %-9s %-16s with one voice: %6.2f %% of a core\n", get_backend_name(backend), name, core_percent);
}

void bench_effects(audio::backend_type backend)
{
    using namespace audio;
    bench_effect(backend, "reverb", reverb_settings{});
    bench_effect(backend, "echo", echo_settings{});
    bench_effect(backend, "chorus", chorus_settings{});
    bench_effect(backend, "flanger", flanger_settings{});
    bench_effect(backend, "distortion", distortion_settings{});
    bench_effect(backend, "ring modulator", ring_modulator_settings{});
    bench_effect(backend, "equalizer", equalizer_settings{});
}

/// How long the system's real device takes to open and close, when it has one.
void bench_open(audio::backend_type backend)
{
    using namespace audio;
    try
    {
        device_config config;
        config.backend = backend;
        const auto begin = clock_type::now();
        auto dev = std::make_unique<device>(config);
        const auto opened = clock_type::now();
        const std::string name = dev->get_device_id();
        const auto rate = dev->get_sample_rate();
        const auto channels = dev->get_channels();
        dev.reset();
        const auto closed = clock_type::now();
        std::printf("device %-9s opens in %7.1f ms, closes in %7.1f ms: %u Hz, %u channels, %s\n",
                    get_backend_name(backend),
                    to_microseconds(opened - begin) / 1000.0,
                    to_microseconds(closed - opened) / 1000.0,
                    rate,
                    channels,
                    name.c_str());
    }
    catch(const audio::exception& e)
    {
        std::printf("device %-9s does not open: %s\n", get_backend_name(backend), e.what());
    }
}
} // namespace

void run_bench()
{
    // First: OpenAL picks its backend once per run, and a real device is one it cannot open after the null one.
    for(const auto backend : audio::get_available_backends())
    {
        bench_open(backend);
    }
    for(const auto backend : audio::get_available_backends())
    {
        bench_mixing(backend);
    }
    for(const auto backend : audio::get_available_backends())
    {
        bench_effects(backend);
        bench_memory(backend);
    }
    std::printf("Run again with --bench-realtime for what the main thread pays, which needs the null device from the start.\n");
}

void run_realtime_bench()
{
    for(const auto backend : audio::get_available_backends())
    {
        bench_one_shots(backend);
        bench_updates(backend);
    }
}

} // namespace test
