#include "test_helpers.h"

#include <suitepp/suite.hpp>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>

namespace test
{

namespace
{
constexpr float LOUDNESS_TOLERANCE_DB = 0.1f;
/// Below this neither backend is really playing the sound in that channel.
constexpr float SILENCE_DB = -60.0f;
constexpr float CLIP_AMPLITUDE = 0.5f;

struct levels
{
    float left{};
    float right{};
};

auto measure(const rendered& output) -> levels
{
    return {rms(output.left) * 1.41421356f / CLIP_AMPLITUDE, rms(output.right) * 1.41421356f / CLIP_AMPLITUDE};
}

/// The same scene on both backends: true when every channel agrees within the tolerance.
auto agrees(const std::function<levels(audio::backend_type)>& scene, const std::string& what) -> bool
{
    const auto openal = scene(audio::backend_type::openal);
    const auto miniaudio = scene(audio::backend_type::miniaudio);
    const auto close = [](float a, float b)
    {
        const float a_db = to_db(a);
        const float b_db = to_db(b);
        return (a_db < SILENCE_DB && b_db < SILENCE_DB) || std::fabs(a_db - b_db) <= LOUDNESS_TOLERANCE_DB;
    };
    const bool is_close = close(openal.left, miniaudio.left) && close(openal.right, miniaudio.right);
    if(!is_close)
    {
        std::printf("%s: openal %.4f %.4f, miniaudio %.4f %.4f\n", what.c_str(), openal.left, openal.right, miniaudio.left, miniaudio.right);
    }
    return is_close;
}

auto render_position(audio::backend_type backend, const audio::float3& position) -> levels
{
    audio::device dev(make_offline_config(backend));
    audio::listener lis;
    face_forward(lis);
    audio::sound snd(make_sine(1000.0f, 1.0f));
    audio::source src;
    src.bind(snd);
    src.set_loop(true);
    src.set_distance(1.0f, 1000.0f);
    src.set_position(position);
    src.play();
    return measure(render(dev, 0.25f, 0.1f));
}

auto render_distance(audio::backend_type backend, float distance, float rolloff) -> levels
{
    audio::device dev(make_offline_config(backend));
    audio::listener lis;
    face_forward(lis);
    audio::sound snd(make_sine(1000.0f, 1.0f));
    audio::source src;
    src.bind(snd);
    src.set_loop(true);
    src.set_distance(1.0f, 20.0f);
    src.set_volume_rolloff(rolloff);
    src.set_position({{0.0f, 0.0f, distance}});
    src.play();
    return measure(render(dev, 0.25f, 0.1f));
}

auto render_filtered(audio::backend_type backend, float frequency, const audio::filter_settings& filter) -> levels
{
    audio::device dev(make_offline_config(backend));
    audio::sound snd(make_sine(frequency, 1.0f));
    audio::source src;
    src.bind(snd);
    src.set_loop(true);
    src.set_direct_filter(filter);
    src.play();
    const auto output = render(dev, 0.25f, 0.1f);
    return {level_at(output.left, frequency) / CLIP_AMPLITUDE, level_at(output.right, frequency) / CLIP_AMPLITUDE};
}
} // namespace

void run_parity_tests()
{
    using namespace audio;

    TEST_CASE("both backends pan alike")
    {
        const float3 positions[] = {{{0, 0, 0}},
                                    {{0, 0, 1}},
                                    {{0, 0, -1}},
                                    {{1, 0, 0}},
                                    {{-1, 0, 0}},
                                    {{0, 1, 0}},
                                    {{0, -1, 0}},
                                    {{0.7071f, 0, 0.7071f}},
                                    {{0.7071f, 0, -0.7071f}},
                                    {{-0.7071f, 0, 0.7071f}},
                                    {{-0.7071f, 0, -0.7071f}},
                                    {{0.3827f, 0, 0.9239f}},
                                    {{0.9239f, 0, 0.3827f}},
                                    {{0.3827f, 0, -0.9239f}},
                                    {{0.9239f, 0, -0.3827f}},
                                    {{0.5f, 0.5f, 0.7071f}},
                                    {{0.5f, 0.5f, -0.7071f}},
                                    {{-0.5f, -0.5f, -0.7071f}}};
        for(const auto& position : positions)
        {
            const std::string what = "position " + std::to_string(position[0]) + " " + std::to_string(position[1]) + " " + std::to_string(position[2]);
            EXPECT(agrees([&position](backend_type backend) { return render_position(backend, position); }, what));
        }
    };

    TEST_CASE("both backends fall off with distance alike")
    {
        const float distances[] = {0.0f, 0.5f, 1.0f, 2.0f, 5.5f, 10.5f, 15.0f, 19.0f, 20.0f, 25.0f, 30.0f, 38.0f, 39.0f, 45.0f};
        const float rolloffs[] = {0.0f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
        for(const float rolloff : rolloffs)
        {
            for(const float distance : distances)
            {
                const std::string what = "distance " + std::to_string(distance) + " rolloff " + std::to_string(rolloff);
                EXPECT(agrees([=](backend_type backend) { return render_distance(backend, distance, rolloff); }, what));
            }
        }
    };

    TEST_CASE("both backends follow a listener alike")
    {
        const auto scene = [](backend_type backend)
        {
            device dev(make_offline_config(backend));
            listener lis;
            // Standing at 10,0,10 looking along +X: world +Z is on the left.
            lis.set_position({{10.0f, 0.0f, 10.0f}});
            lis.set_orientation({{1.0f, 0.0f, 0.0f}}, {{0.0f, 1.0f, 0.0f}});
            sound snd(make_sine(1000.0f, 1.0f));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_distance(1.0f, 100.0f);
            src.set_position({{10.0f, 0.0f, 15.0f}});
            src.play();
            return measure(render(dev, 0.25f, 0.1f));
        };
        EXPECT(agrees(scene, "turned listener"));
    };

    TEST_CASE("both backends play a 2D voice, a stereo clip and a mono output alike")
    {
        const auto voice_2d = [](backend_type backend)
        {
            device dev(make_offline_config(backend));
            sound snd(make_sine(1000.0f, 1.0f));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_source_relative(true);
            src.set_volume_rolloff(0.0f);
            src.set_position({{0.0f, 0.0f, 0.0f}});
            src.play();
            return measure(render(dev, 0.25f, 0.1f));
        };
        EXPECT(agrees(voice_2d, "2D voice"));

        const auto stereo_far = [](backend_type backend)
        {
            device dev(make_offline_config(backend));
            listener lis;
            face_forward(lis);
            sound snd(make_sine(1000.0f, 1.0f, SAMPLE_RATE, 2));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_distance(1.0f, 20.0f);
            src.set_position({{30.0f, 0.0f, 0.0f}});
            src.play();
            return measure(render(dev, 0.25f, 0.1f));
        };
        EXPECT(agrees(stereo_far, "stereo clip far to the side"));

        const auto mono_output = [](backend_type backend)
        {
            auto config = make_offline_config(backend);
            config.offline_channels = 1;
            device dev(config);
            listener lis;
            face_forward(lis);
            sound snd(make_sine(1000.0f, 1.0f));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_distance(1.0f, 1000.0f);
            src.set_position({{5.0f, 0.0f, 0.0f}});
            src.play();
            std::vector<float> samples(std::size_t(SAMPLE_RATE) / 4);
            dev.render(samples.data(), samples.size());
            dev.render(samples.data(), samples.size());
            const float level = rms(samples) * 1.41421356f / CLIP_AMPLITUDE;
            return levels{level, level};
        };
        EXPECT(agrees(mono_output, "mono output"));
    };

    TEST_CASE("both backends scale volumes alike")
    {
        const auto scene = [](backend_type backend)
        {
            device dev(make_offline_config(backend));
            listener lis;
            face_forward(lis);
            lis.set_volume(0.5f);
            sound snd(make_sine(1000.0f, 1.0f));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_volume(0.25f);
            src.play();
            return measure(render(dev, 0.25f, 0.1f));
        };
        EXPECT(agrees(scene, "listener and source volume"));
    };

    TEST_CASE("both backends filter the direct sound alike")
    {
        filter_settings low_pass;
        low_pass.gain_high = 0.1f;
        filter_settings high_pass;
        high_pass.gain_low = 0.1f;
        filter_settings muffled;
        muffled.gain = 0.5f;
        muffled.gain_low = 0.5f;
        muffled.gain_high = 0.25f;
        const float frequencies[] = {60.0f, 250.0f, 1000.0f, 5000.0f, 12000.0f};
        const filter_settings filters[] = {low_pass, high_pass, muffled};
        for(const auto& filter : filters)
        {
            for(const float frequency : frequencies)
            {
                const auto openal = render_filtered(backend_type::openal, frequency, filter);
                const auto miniaudio = render_filtered(backend_type::miniaudio, frequency, filter);
                const float difference = std::fabs(to_db(openal.left) - to_db(miniaudio.left));
                std::printf("filter %.2f %.2f %.2f at %5.0f Hz: openal %6.2f dB, miniaudio %6.2f dB\n",
                            filter.gain,
                            filter.gain_low,
                            filter.gain_high,
                            frequency,
                            to_db(openal.left),
                            to_db(miniaudio.left));
                EXPECT(difference < 1.0f);
            }
        }
    };

    TEST_CASE("resampling quality")
    {
        // A tone from a low rate clip: what the resampler adds above it are images of the tone that the
        // clip never had, and the less of them the cleaner it sounds.
        const auto measure_images = [](backend_type backend, std::uint32_t rate, float frequency, float pitch)
        {
            device dev(make_offline_config(backend));
            sound snd(make_sine(frequency, 1.0f, rate));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_pitch(pitch);
            src.play();
            const auto output = render(dev, 0.5f, 0.1f);
            const float played = frequency * pitch;
            const float tone_level = level_at(output.left, played);
            float image = 0.0f;
            const float effective_rate = float(rate) * pitch;
            for(int order = 1; order <= 3; ++order)
            {
                // Only what lands below half the output's rate: anything above it folds onto something else.
                const float frequencies[] = {float(order) * effective_rate - played, float(order) * effective_rate + played};
                for(const float frequency : frequencies)
                {
                    if(frequency < float(SAMPLE_RATE) * 0.49f)
                    {
                        image = std::max(image, level_at(output.left, frequency));
                    }
                }
            }
            return to_db(image) - to_db(tone_level);
        };
        struct quality_case
        {
            std::uint32_t rate;
            float frequency;
            float pitch;
        };
        const quality_case cases[] = {{22050, 1000.0f, 1.0f}, {22050, 5000.0f, 1.0f}, {11025, 3000.0f, 1.0f}, {44100, 10000.0f, 1.0f}, {48000, 3000.0f, 0.7f}, {48000, 8000.0f, 0.5f}};
        for(const auto& c : cases)
        {
            const float openal = measure_images(backend_type::openal, c.rate, c.frequency, c.pitch);
            const float miniaudio = measure_images(backend_type::miniaudio, c.rate, c.frequency, c.pitch);
            std::printf("resampler %5u Hz clip, %5.0f Hz tone, pitch %.1f: images openal %6.1f dB, miniaudio %6.1f dB\n", c.rate, c.frequency, c.pitch, openal, miniaudio);
            EXPECT(miniaudio < openal + 3.0f);
        }
    };

    TEST_CASE("both backends shift pitch for a moving sound alike")
    {
        const auto measure_shift = [](backend_type backend)
        {
            device dev(make_offline_config(backend));
            listener lis;
            face_forward(lis);
            sound snd(make_sine(1000.0f, 1.0f));
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.set_distance(1.0f, 1000.0f);
            src.set_position({{0.0f, 0.0f, 10.0f}});
            // Moving away at a tenth of the speed of sound: 1000 Hz becomes 1000 / 1.1.
            src.set_velocity({{0.0f, 0.0f, 34.33f}});
            src.play();
            render(dev, 0.05f);
            const auto output = render(dev, 0.25f);
            return std::make_pair(level_at(output.left, 1000.0f / 1.1f), level_at(output.left, 1000.0f));
        };
        const auto openal = measure_shift(backend_type::openal);
        const auto miniaudio = measure_shift(backend_type::miniaudio);
        EXPECT(openal.first > 10.0f * openal.second);
        EXPECT(miniaudio.first > 10.0f * miniaudio.second);
    };
}

} // namespace test
