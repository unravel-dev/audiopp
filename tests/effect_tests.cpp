#include "test_helpers.h"

#include <suitepp/suite.hpp>

#include <algorithm>
#include <cstdio>
#include <functional>

namespace test
{

namespace
{
constexpr float TONE_AMPLITUDE = 0.5f;

/// A source that plays only into its effect sends, on top of the listener.
void make_send_only(audio::source& src)
{
    audio::filter_settings silent;
    silent.gain = 0.0f;
    src.set_direct_filter(silent);
    src.set_source_relative(true);
    src.set_volume_rolloff(0.0f);
    src.set_position({{0.0f, 0.0f, 0.0f}});
}

/// What an effect makes of a clip, with the clip's direct sound left out.
template <typename Settings>
auto render_wet(audio::backend_type backend, const Settings& settings, audio::sound_data&& clip, float seconds, bool is_looping = false) -> rendered
{
    audio::device dev(make_offline_config(backend));
    audio::effect fx(settings);
    audio::sound snd(std::move(clip));
    audio::source src;
    src.bind(snd);
    src.set_loop(is_looping);
    make_send_only(src);
    src.add_effect(fx);
    src.play();
    return render(dev, seconds);
}

auto mono_of(const rendered& output) -> std::vector<float>
{
    std::vector<float> mono(output.left.size());
    for(std::size_t i = 0; i < mono.size(); ++i)
    {
        mono[i] = (output.left[i] + output.right[i]) * 0.5f;
    }
    return mono;
}

auto slice(const std::vector<float>& samples, float begin_seconds, float end_seconds) -> std::vector<float>
{
    const auto begin = std::min(std::size_t(begin_seconds * float(SAMPLE_RATE)), samples.size());
    const auto end = std::min(std::size_t(end_seconds * float(SAMPLE_RATE)), samples.size());
    return std::vector<float>(samples.begin() + std::ptrdiff_t(begin), samples.begin() + std::ptrdiff_t(end));
}

/// How long the sound takes to fall by 60 dB, from the slope of its remaining energy between -5 and -25 dB.
auto measure_decay_seconds(const std::vector<float>& left, const std::vector<float>& right) -> float
{
    std::vector<double> remaining(left.size() + 1, 0.0);
    for(std::size_t i = left.size(); i > 0; --i)
    {
        remaining[i - 1] = remaining[i] + double(left[i - 1]) * double(left[i - 1]) + double(right[i - 1]) * double(right[i - 1]);
    }
    if(remaining[0] <= 0.0)
    {
        return 0.0f;
    }
    std::size_t at_5_db = 0;
    std::size_t at_25_db = 0;
    for(std::size_t i = 0; i < remaining.size(); ++i)
    {
        const double db = 10.0 * std::log10(std::max(remaining[i] / remaining[0], 1e-12));
        if(db > -5.0)
        {
            at_5_db = i;
        }
        if(db > -25.0)
        {
            at_25_db = i;
        }
    }
    return 3.0f * float(at_25_db - at_5_db) / float(SAMPLE_RATE);
}

/// The first sample above a small level, in seconds.
auto find_first_sound(const std::vector<float>& samples, std::size_t from = 0) -> float
{
    for(std::size_t i = from; i < samples.size(); ++i)
    {
        if(std::fabs(samples[i]) > 1e-3f)
        {
            return float(i) / float(SAMPLE_RATE);
        }
    }
    return -1.0f;
}

auto is_within_db(float actual, float expected, float tolerance_db) -> bool
{
    return std::fabs(to_db(actual) - to_db(expected)) <= tolerance_db;
}

auto tone(float frequency, float amplitude = TONE_AMPLITUDE) -> audio::sound_data
{
    return make_sine(frequency, 1.0f, SAMPLE_RATE, 1, amplitude);
}

/// A short burst at the start of a clip, for what follows it to be the effect alone.
auto burst(float seconds) -> audio::sound_data
{
    auto data = make_sine(1000.0f, seconds);
    auto* samples = reinterpret_cast<std::int16_t*>(data.data.data());
    const auto length = std::size_t(0.01f * float(SAMPLE_RATE));
    for(std::size_t i = length; i < data.info.frames; ++i)
    {
        samples[i] = 0;
    }
    return data;
}
} // namespace

void run_effect_tests(audio::backend_type backend)
{
    using namespace audio;
    const std::string name = std::string(" [") + get_backend_name(backend) + "]";
    const auto offline = make_offline_config(backend);

    TEST_CASE("an effect is valid, knows its type and changes settings" + name)
    {
        device dev(offline);
        effect fx;
        EXPECT(fx.is_valid());
        EXPECT(fx.get_type() == effect_type::none);
        fx.set(reverb_settings{});
        EXPECT(fx.get_type() == effect_type::reverb);
        fx.set(reverb_settings{});
        EXPECT(fx.get_type() == effect_type::reverb);
        fx.set(echo_settings{});
        EXPECT(fx.get_type() == effect_type::echo);
        fx.set_gain(0.5f);
        EXPECT(fx.get_gain() == 0.5f);
        fx.set_gain(2.0f);
        EXPECT(fx.get_gain() == 1.0f);
        fx.set_gain(-1.0f);
        EXPECT(fx.get_gain() == 0.0f);

        effect moved(std::move(fx));
        EXPECT(moved.get_type() == effect_type::echo);
        EXPECT(!fx.is_valid());
    };

    TEST_CASE("an effect with no settings adds nothing" + name)
    {
        device dev(offline);
        effect fx;
        sound snd(tone(1000.0f));
        source src;
        src.bind(snd);
        make_send_only(src);
        EXPECT(src.add_effect(fx));
        src.play();
        EXPECT(peak(render(dev, 0.1f).left) < 1e-4f);
    };

    TEST_CASE("a source has three sends, and a send changes in place" + name)
    {
        device dev(offline);
        echo_settings settings;
        effect first(settings);
        effect second(settings);
        effect third(settings);
        effect fourth(settings);
        source src;
        EXPECT(src.add_effect(first));
        EXPECT(src.add_effect(second));
        EXPECT(src.add_effect(third));
        EXPECT(!src.add_effect(fourth));
        EXPECT(src.has_effect(first));
        EXPECT(!src.has_effect(fourth));

        effect_send quieter;
        quieter.gain = 0.5f;
        EXPECT(src.add_effect(first, quieter));

        src.remove_effect(second);
        EXPECT(!src.has_effect(second));
        EXPECT(src.add_effect(fourth));
    };

    TEST_CASE("sends keep through a new sound and a replay" + name)
    {
        device dev(offline);
        echo_settings settings;
        settings.delay = 0.05f;
        settings.feedback = 0.0f;
        settings.spread = 0.0f;
        effect fx(settings);
        sound first(tone(1000.0f));
        sound second(tone(1000.0f));
        source src;
        make_send_only(src);
        src.add_effect(fx);
        src.bind(first);
        src.set_loop(true);
        src.play();
        EXPECT(rms(render(dev, 0.1f, 0.1f).left) > 0.01f);
        src.bind(second);
        src.set_loop(true);
        src.play();
        EXPECT(rms(render(dev, 0.1f, 0.1f).left) > 0.01f);
        src.stop();
        src.set_loop(true);
        src.play();
        EXPECT(rms(render(dev, 0.1f, 0.1f).left) > 0.01f);
    };

    TEST_CASE("an effect and a source can go away in any order" + name)
    {
        device dev(offline);
        sound snd(tone(1000.0f));
        {
            reverb_settings settings;
            effect fx(settings);
            source src;
            src.bind(snd);
            src.set_loop(true);
            src.add_effect(fx);
            src.play();
            render(dev, 0.05f);
        }
        {
            source src;
            src.bind(snd);
            src.set_loop(true);
            make_send_only(src);
            {
                effect fx{reverb_settings{}};
                src.add_effect(fx);
                src.play();
                render(dev, 0.05f);
                EXPECT(src.has_effect(fx));
            }
            render(dev, 0.05f);
            EXPECT(src.is_playing());
            EXPECT(peak(render(dev, 0.05f).left) < 1e-4f);
        }
        render(dev, 0.05f);
        EXPECT(true);
    };

    TEST_CASE("every effect runs through every setting change without blowing up" + name)
    {
        device dev(offline);
        sound snd(tone(1000.0f, 1.0f));
        source src;
        src.bind(snd);
        src.set_loop(true);
        effect fx;
        src.add_effect(fx);
        src.play();
        const auto run_and_check = [&]()
        {
            const auto output = render(dev, 0.1f);
            for(const float sample : output.left)
            {
                if(!std::isfinite(sample))
                {
                    return false;
                }
            }
            return peak(output.left) < 16.0f;
        };

        reverb_settings reverb;
        fx.set(reverb);
        EXPECT(run_and_check());
        reverb.decay_time = 20.0f;
        reverb.density = 0.0f;
        reverb.diffusion = 0.0f;
        reverb.decay_high_ratio = 2.0f;
        reverb.late_gain = 10.0f;
        fx.set(reverb);
        EXPECT(run_and_check());
        reverb.decay_time = 0.1f;
        reverb.decay_high_ratio = 0.1f;
        reverb.reflections_delay = 0.3f;
        reverb.late_delay = 0.1f;
        fx.set(reverb);
        EXPECT(run_and_check());

        echo_settings echo;
        fx.set(echo);
        EXPECT(run_and_check());
        echo.delay = 0.207f;
        echo.second_delay = 0.404f;
        echo.feedback = 1.0f;
        echo.damping = 0.99f;
        fx.set(echo);
        EXPECT(run_and_check());
        echo.delay = 0.0f;
        echo.second_delay = 0.0f;
        echo.feedback = 0.0f;
        fx.set(echo);
        EXPECT(run_and_check());

        chorus_settings chorus;
        fx.set(chorus);
        EXPECT(run_and_check());
        chorus.depth = 1.0f;
        chorus.feedback = 0.9f;
        chorus.rate = 10.0f;
        chorus.phase = -180;
        chorus.waveform = effect_waveform::sinusoid;
        fx.set(chorus);
        EXPECT(run_and_check());

        flanger_settings flanger;
        fx.set(flanger);
        EXPECT(run_and_check());
        flanger.delay = 0.0f;
        flanger.feedback = -0.9f;
        flanger.phase = 180;
        fx.set(flanger);
        EXPECT(run_and_check());

        distortion_settings distortion;
        fx.set(distortion);
        EXPECT(run_and_check());
        distortion.edge = 1.0f;
        distortion.gain = 1.0f;
        fx.set(distortion);
        EXPECT(run_and_check());

        ring_modulator_settings ring;
        fx.set(ring);
        EXPECT(run_and_check());
        ring.waveform = effect_waveform::square;
        ring.highpass_cutoff = 0.0f;
        fx.set(ring);
        EXPECT(run_and_check());
        ring.waveform = effect_waveform::sawtooth;
        ring.frequency = 8000.0f;
        fx.set(ring);
        EXPECT(run_and_check());

        equalizer_settings equalizer;
        equalizer.low_gain = 7.943f;
        equalizer.mid1_gain = 0.126f;
        equalizer.mid2_gain = 7.943f;
        equalizer.high_gain = 0.126f;
        fx.set(equalizer);
        EXPECT(run_and_check());

    };

    TEST_CASE("a tail rings on after the sound and its send end" + name)
    {
        reverb_settings settings;
        settings.decay_time = 1.0f;
        device dev(offline);
        effect fx(settings);
        sound snd(tone(1000.0f));
        source src;
        src.bind(snd);
        src.set_loop(true);
        make_send_only(src);
        src.add_effect(fx);
        src.play();
        render(dev, 0.3f);
        src.remove_effect(fx);
        EXPECT(rms(render(dev, 0.1f, 0.05f).left) > 1e-4f);
        src.stop();
        EXPECT(rms(render(dev, 0.1f).left) > 1e-5f);
    };

    TEST_CASE("the send and effect gains scale what it adds" + name)
    {
        echo_settings settings;
        settings.delay = 0.05f;
        settings.second_delay = 0.0f;
        settings.feedback = 0.0f;
        settings.spread = 0.0f;
        const auto measure = [&](float send_gain, float effect_gain)
        {
            device dev(offline);
            effect fx(settings);
            fx.set_gain(effect_gain);
            sound snd(tone(1000.0f));
            source src;
            src.bind(snd);
            src.set_loop(true);
            make_send_only(src);
            effect_send send;
            send.gain = send_gain;
            src.add_effect(fx, send);
            src.play();
            return rms(render(dev, 0.2f, 0.1f).left);
        };
        const float full = measure(1.0f, 1.0f);
        EXPECT(full > 0.01f);
        EXPECT(is_within_db(measure(0.5f, 1.0f), full * 0.5f, 0.2f));
        EXPECT(is_within_db(measure(1.0f, 0.5f), full * 0.5f, 0.2f));
    };

    TEST_CASE("a send's filter shapes only what it sends" + name)
    {
        echo_settings settings;
        settings.delay = 0.05f;
        settings.second_delay = 0.0f;
        settings.feedback = 0.0f;
        settings.spread = 0.0f;
        const auto measure = [&](float frequency, float gain_high)
        {
            device dev(offline);
            effect fx(settings);
            sound snd(tone(frequency));
            source src;
            src.bind(snd);
            src.set_loop(true);
            make_send_only(src);
            effect_send send;
            send.filter.gain_high = gain_high;
            src.add_effect(fx, send);
            src.play();
            return rms(render(dev, 0.2f, 0.1f).left);
        };
        EXPECT(is_within_db(measure(200.0f, 0.1f), measure(200.0f, 1.0f), 0.5f));
        EXPECT(measure(10000.0f, 0.1f) < measure(10000.0f, 1.0f) * 0.1f);
    };
}

void run_effect_parity_tests()
{
    using namespace audio;
    const backend_type openal = backend_type::openal;
    const backend_type miniaudio = backend_type::miniaudio;

    TEST_CASE("both backends decay a reverb alike")
    {
        struct reverb_case
        {
            float decay;
            float high_ratio;
            float density;
        };
        const reverb_case cases[] = {{0.5f, 1.0f, 1.0f}, {1.49f, 0.83f, 1.0f}, {3.0f, 0.83f, 1.0f}, {1.49f, 0.83f, 0.3f}};
        for(const auto& c : cases)
        {
            reverb_settings settings;
            settings.decay_time = c.decay;
            settings.decay_high_ratio = c.high_ratio;
            settings.density = c.density;
            const auto a = render_wet(openal, settings, burst(0.5f), c.decay * 2.0f + 1.0f);
            const auto b = render_wet(miniaudio, settings, burst(0.5f), c.decay * 2.0f + 1.0f);
            const float decay_a = measure_decay_seconds(a.left, a.right);
            const float decay_b = measure_decay_seconds(b.left, b.right);
            const float level_a = rms(mono_of(a), 0, SAMPLE_RATE / 4);
            const float level_b = rms(mono_of(b), 0, SAMPLE_RATE / 4);
            const float width_a = rms(a.left, 0, SAMPLE_RATE / 4) / std::max(rms(a.right, 0, SAMPLE_RATE / 4), 1e-6f);
            const float width_b = rms(b.left, 0, SAMPLE_RATE / 4) / std::max(rms(b.right, 0, SAMPLE_RATE / 4), 1e-6f);
            std::printf("reverb decay %.2f ratio %.2f density %.1f: decay openal %.2f miniaudio %.2f; level %.1f dB vs %.1f dB; left/right %.2f vs %.2f; first sound %.4f vs %.4f\n",
                        c.decay,
                        c.high_ratio,
                        c.density,
                        decay_a,
                        decay_b,
                        to_db(level_a),
                        to_db(level_b),
                        width_a,
                        width_b,
                        find_first_sound(a.left),
                        find_first_sound(b.left));
            EXPECT(std::fabs(decay_b - decay_a) < 0.15f * decay_a);
            EXPECT(std::fabs(to_db(level_a) - to_db(level_b)) < 1.5f);
        }

        // The two parts of a room on their own: the reflections, then the tail.
        reverb_settings reflections;
        reflections.late_gain = 0.0f;
        reflections.reflections_gain = 1.0f;
        reverb_settings late;
        late.reflections_gain = 0.0f;
        const auto reflections_a = mono_of(render_wet(openal, reflections, burst(0.5f), 0.5f));
        const auto reflections_b = mono_of(render_wet(miniaudio, reflections, burst(0.5f), 0.5f));
        const auto late_a = mono_of(render_wet(openal, late, burst(0.5f), 2.0f));
        const auto late_b = mono_of(render_wet(miniaudio, late, burst(0.5f), 2.0f));
        std::printf("reverb reflections %.1f dB vs %.1f dB; late %.1f dB vs %.1f dB\n", to_db(rms(reflections_a)), to_db(rms(reflections_b)), to_db(rms(late_a)), to_db(rms(late_b)));
        EXPECT(std::fabs(to_db(rms(reflections_a)) - to_db(rms(reflections_b))) < 1.5f);
        EXPECT(std::fabs(to_db(rms(late_a)) - to_db(rms(late_b))) < 1.5f);

        // A room that loses its highs first, against one that does not.
        reverb_settings dark;
        dark.decay_high_ratio = 0.3f;
        reverb_settings bright;
        bright.decay_high_ratio = 1.0f;
        const auto high_tone = [](float seconds)
        {
            auto data = make_sine(8000.0f, seconds);
            auto* samples = reinterpret_cast<std::int16_t*>(data.data.data());
            for(std::size_t i = std::size_t(0.05f * float(SAMPLE_RATE)); i < data.info.frames; ++i)
            {
                samples[i] = 0;
            }
            return data;
        };
        const auto dark_a = render_wet(openal, dark, high_tone(0.1f), 2.0f);
        const auto dark_b = render_wet(miniaudio, dark, high_tone(0.1f), 2.0f);
        const auto bright_a = render_wet(openal, bright, high_tone(0.1f), 2.0f);
        const auto bright_b = render_wet(miniaudio, bright, high_tone(0.1f), 2.0f);
        const float dark_decay_a = measure_decay_seconds(dark_a.left, dark_a.right);
        const float dark_decay_b = measure_decay_seconds(dark_b.left, dark_b.right);
        const float bright_decay_a = measure_decay_seconds(bright_a.left, bright_a.right);
        const float bright_decay_b = measure_decay_seconds(bright_b.left, bright_b.right);
        std::printf("reverb 8 kHz decay: ratio 0.3 %.2f vs %.2f; ratio 1.0 %.2f vs %.2f\n", dark_decay_a, dark_decay_b, bright_decay_a, bright_decay_b);
        EXPECT(dark_decay_b < 0.7f * bright_decay_b);
    };

    TEST_CASE("both backends echo alike")
    {
        echo_settings settings;
        settings.delay = 0.1f;
        settings.second_delay = 0.05f;
        settings.feedback = 0.5f;
        settings.damping = 0.0f;
        settings.spread = -1.0f;
        const auto a = render_wet(openal, settings, burst(0.01f), 0.6f);
        const auto b = render_wet(miniaudio, settings, burst(0.01f), 0.6f);
        const float taps[] = {0.1f, 0.15f, 0.25f, 0.3f, 0.4f, 0.45f};
        for(const float tap : taps)
        {
            const float left_a = rms(slice(a.left, tap, tap + 0.012f));
            const float left_b = rms(slice(b.left, tap, tap + 0.012f));
            const float right_a = rms(slice(a.right, tap, tap + 0.012f));
            const float right_b = rms(slice(b.right, tap, tap + 0.012f));
            std::printf("echo tap %.2f: left %.4f vs %.4f, right %.4f vs %.4f\n", tap, left_a, left_b, right_a, right_b);
            EXPECT(std::fabs(left_a - left_b) < 0.02f);
            EXPECT(std::fabs(right_a - right_b) < 0.02f);
        }
    };

    TEST_CASE("both backends send a stereo clip alike")
    {
        const float amplitude = 0.25f;
        echo_settings settings;
        settings.delay = 0.1f;
        settings.second_delay = 0.05f;
        settings.feedback = 0.0f;
        settings.damping = 0.0f;
        settings.spread = -1.0f;
        const auto a = render_wet(openal, settings, make_sine(1000.0f, 0.02f, SAMPLE_RATE, 2, amplitude), 0.3f);
        const auto b = render_wet(miniaudio, settings, make_sine(1000.0f, 0.02f, SAMPLE_RATE, 2, amplitude), 0.3f);
        const auto one_channel_a = render_wet(openal, settings, make_sine(1000.0f, 0.02f, SAMPLE_RATE, 1, amplitude), 0.3f);
        const float level_a = rms(slice(a.right, 0.1f, 0.12f));
        const float level_b = rms(slice(b.right, 0.1f, 0.12f));
        std::printf("stereo send %.4f vs %.4f, a mono one on openal %.4f\n", level_a, level_b, rms(slice(one_channel_a.right, 0.1f, 0.12f)));
        EXPECT(level_a > 0.01f);
        EXPECT(is_within_db(level_b, level_a, 0.5f));
    };

    TEST_CASE("both backends chorus and flange alike")
    {
        // No feedback: OpenAL Soft 1.24.3 takes it from almost no delay, so only there do both mean the same.
        chorus_settings chorus;
        chorus.feedback = 0.0f;
        const auto chorus_a = render_wet(openal, chorus, tone(1000.0f), 1.0f, true);
        const auto chorus_b = render_wet(miniaudio, chorus, tone(1000.0f), 1.0f, true);
        std::printf("chorus level %.4f %.4f vs %.4f %.4f\n", rms(chorus_a.left), rms(chorus_a.right), rms(chorus_b.left), rms(chorus_b.right));
        EXPECT(is_within_db(rms(chorus_b.left), rms(chorus_a.left), 3.0f));
        EXPECT(is_within_db(rms(chorus_b.right), rms(chorus_a.right), 3.0f));

        chorus.depth = 0.0f;
        const auto impulse_a = render_wet(openal, chorus, burst(0.1f), 0.1f);
        const auto impulse_b = render_wet(miniaudio, chorus, burst(0.1f), 0.1f);
        std::printf("chorus first sound %.4f vs %.4f\n", find_first_sound(impulse_a.left), find_first_sound(impulse_b.left));
        EXPECT(std::fabs(find_first_sound(impulse_a.left) - find_first_sound(impulse_b.left)) < 0.012f);

        flanger_settings flanger;
        flanger.feedback = 0.0f;
        const auto flanger_a = render_wet(openal, flanger, tone(1000.0f), 1.0f, true);
        const auto flanger_b = render_wet(miniaudio, flanger, tone(1000.0f), 1.0f, true);
        std::printf("flanger level %.4f %.4f vs %.4f %.4f\n", rms(flanger_a.left), rms(flanger_a.right), rms(flanger_b.left), rms(flanger_b.right));
        EXPECT(is_within_db(rms(flanger_b.left), rms(flanger_a.left), 3.0f));
        EXPECT(is_within_db(rms(flanger_b.right), rms(flanger_a.right), 3.0f));
    };

    TEST_CASE("both backends distort alike")
    {
        distortion_settings settings;
        settings.edge = 0.5f;
        settings.gain = 0.5f;
        settings.band_center = 3000.0f;
        settings.band_width = 6000.0f;
        const auto a = render_wet(openal, settings, tone(1000.0f), 0.5f, true);
        const auto b = render_wet(miniaudio, settings, tone(1000.0f), 0.5f, true);
        const auto a_tail = slice(a.left, 0.1f, 0.5f);
        const auto b_tail = slice(b.left, 0.1f, 0.5f);
        std::printf("distortion level %.4f vs %.4f; 1k %.4f vs %.4f; 3k %.4f vs %.4f; 5k %.4f vs %.4f\n",
                    rms(a_tail),
                    rms(b_tail),
                    level_at(a_tail, 1000.0f),
                    level_at(b_tail, 1000.0f),
                    level_at(a_tail, 3000.0f),
                    level_at(b_tail, 3000.0f),
                    level_at(a_tail, 5000.0f),
                    level_at(b_tail, 5000.0f));
        EXPECT(is_within_db(rms(b_tail), rms(a_tail), 4.0f));
        // Harmonics a sine alone does not have: it is distorting.
        EXPECT(level_at(b_tail, 3000.0f) > 0.05f * level_at(b_tail, 1000.0f));
    };

    TEST_CASE("both backends ring modulate alike")
    {
        ring_modulator_settings settings;
        settings.frequency = 300.0f;
        settings.highpass_cutoff = 100.0f;
        const auto a = render_wet(openal, settings, tone(1000.0f), 0.5f, true);
        const auto b = render_wet(miniaudio, settings, tone(1000.0f), 0.5f, true);
        const auto a_tail = slice(a.left, 0.1f, 0.5f);
        const auto b_tail = slice(b.left, 0.1f, 0.5f);
        std::printf("ring 700 %.4f vs %.4f; 1300 %.4f vs %.4f; 1000 %.4f vs %.4f\n",
                    level_at(a_tail, 700.0f),
                    level_at(b_tail, 700.0f),
                    level_at(a_tail, 1300.0f),
                    level_at(b_tail, 1300.0f),
                    level_at(a_tail, 1000.0f),
                    level_at(b_tail, 1000.0f));
        EXPECT(is_within_db(level_at(b_tail, 700.0f), level_at(a_tail, 700.0f), 1.5f));
        EXPECT(is_within_db(level_at(b_tail, 1300.0f), level_at(a_tail, 1300.0f), 1.5f));
        EXPECT(level_at(b_tail, 1000.0f) < 0.05f * level_at(b_tail, 700.0f));
    };

    TEST_CASE("both backends equalize alike")
    {
        equalizer_settings settings;
        settings.low_gain = 4.0f;
        settings.low_cutoff = 200.0f;
        settings.mid1_gain = 0.25f;
        settings.mid1_center = 1000.0f;
        settings.mid1_width = 1.0f;
        settings.mid2_gain = 2.0f;
        settings.mid2_center = 4000.0f;
        settings.mid2_width = 1.0f;
        settings.high_gain = 0.5f;
        settings.high_cutoff = 10000.0f;
        const float frequencies[] = {60.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 7000.0f, 10000.0f, 16000.0f};
        for(const float frequency : frequencies)
        {
            const auto a = render_wet(openal, settings, tone(frequency), 0.5f, true);
            const auto b = render_wet(miniaudio, settings, tone(frequency), 0.5f, true);
            const float level_a = level_at(slice(a.left, 0.1f, 0.5f), frequency);
            const float level_b = level_at(slice(b.left, 0.1f, 0.5f), frequency);
            std::printf("equalizer %6.0f Hz: %6.2f dB vs %6.2f dB\n", frequency, to_db(level_a), to_db(level_b));
            EXPECT(std::fabs(to_db(level_a) - to_db(level_b)) < 1.5f);
        }
    };

}

} // namespace test
