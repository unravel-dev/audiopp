#include "test_helpers.h"

#include <suitepp/suite.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sstream>
#include <thread>

namespace test
{

namespace
{
constexpr float POSITION_TOLERANCE = 0.03f;
/// How far past its length a sound may still sound.
constexpr float MAX_END_DELAY = 0.025f;

auto is_near(float actual, float expected, float tolerance) -> bool
{
    return std::fabs(actual - expected) <= tolerance;
}

auto make_silent_sound_data() -> audio::sound_data
{
    return make_sine(0.0f, 1.0f, 22050);
}

auto get_state_name(const audio::source& source) -> std::string
{
    if(source.is_playing())
    {
        return "playing";
    }
    if(source.is_paused())
    {
        return "paused";
    }
    if(source.is_stopped())
    {
        return "stopped";
    }
    return "initial";
}

/// How long a sound of this many seconds really plays: up to the last frame above silence.
auto get_played_seconds(const rendered& output) -> float
{
    std::size_t last = 0;
    for(std::size_t i = 0; i < output.left.size(); ++i)
    {
        if(std::fabs(output.left[i]) > 1e-4f)
        {
            last = i;
        }
    }
    return float(last + 1) / float(SAMPLE_RATE);
}

/// Where a listener faces, and the positions that should be in front of it and on its right.
struct listener_pose
{
    audio::float3 forward;
    audio::float3 in_front;
    audio::float3 on_the_right;
};

auto render_heard_at(audio::backend_type backend, const audio::float3& forward, const audio::float3& position, bool is_relative) -> rendered
{
    audio::device dev(make_offline_config(backend));
    audio::listener lis;
    lis.set_position({{0.0f, 0.0f, 0.0f}});
    lis.set_orientation(forward, {{0.0f, 1.0f, 0.0f}});
    audio::sound snd(make_sine(1000.0f, 1.0f));
    audio::source src;
    src.bind(snd);
    src.set_loop(true);
    src.set_distance(1.0f, 1000.0f);
    src.set_source_relative(is_relative);
    src.set_position(position);
    src.play();
    return render(dev, 0.25f, 0.1f);
}

/// A sound in front is this much louder in each ear than the same sound behind.
constexpr float MIN_FRONT_OVER_BACK = 1.3f;
/// A sound on one side is at least this much louder in that ear.
constexpr float MIN_NEAR_EAR_OVER_FAR = 4.0f;

void expect_heard_in_place(audio::backend_type backend, const listener_pose& pose, bool is_relative)
{
    const audio::float3 behind{{-pose.in_front[0], -pose.in_front[1], -pose.in_front[2]}};
    const auto front_sound = render_heard_at(backend, pose.forward, pose.in_front, is_relative);
    const auto back_sound = render_heard_at(backend, pose.forward, behind, is_relative);
    const auto right_sound = render_heard_at(backend, pose.forward, pose.on_the_right, is_relative);
    EXPECT(rms(front_sound.left) > rms(back_sound.left) * MIN_FRONT_OVER_BACK);
    EXPECT(rms(front_sound.right) > rms(back_sound.right) * MIN_FRONT_OVER_BACK);
    EXPECT(is_near(rms(front_sound.left), rms(front_sound.right), POSITION_TOLERANCE));
    EXPECT(rms(right_sound.right) > rms(right_sound.left) * MIN_NEAR_EAR_OVER_FAR);
}
} // namespace

void run_backend_tests(audio::backend_type backend, const std::string& /*data_path*/)
{
    using namespace audio;
    const std::string name = std::string(" [") + get_backend_name(backend) + "]";
    const auto offline = make_offline_config(backend);
    const auto null = make_null_config(backend);

    // First: OpenAL picks its backend once per run, so the null device has to be what it opens first.
    TEST_CASE("device pause and resume" + name)
    {
        device dev(null);
        EXPECT(!dev.is_paused());
        EXPECT(dev.pause());
        EXPECT(dev.is_paused());
        EXPECT(dev.pause());
        EXPECT(dev.is_paused());
        dev.resume();
        EXPECT(!dev.is_paused());
        dev.resume();
        EXPECT(!dev.is_paused());
    };

    TEST_CASE("device holds sources on disconnect" + name)
    {
        // The extension is experimental: this fails when an OpenAL Soft update renames it, which would
        // otherwise bring back stopped sources without any other test noticing.
        device dev(null);
        EXPECT(dev.holds_sources_on_disconnect());
    };

    TEST_CASE("device reconnect keeps a playing source" + name)
    {
        device dev(null);
        EXPECT(dev.is_connected());
        sound snd(make_silent_sound_data());
        source src;
        src.bind(snd);
        src.set_loop(true);
        src.play();
        EXPECT(src.is_playing());
        EXPECT(dev.reconnect());
        EXPECT(dev.is_connected());
        EXPECT(src.is_playing());
    };

    TEST_CASE("a paused device stays paused through a reconnect" + name)
    {
        device dev(null);
        sound snd(make_sine(1000.0f, 0.05f));
        source src;
        src.bind(snd);
        src.play();
        EXPECT(dev.pause());
        EXPECT(dev.reconnect());
        EXPECT(dev.is_paused());
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        EXPECT(src.is_playing());
        dev.resume();
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while(src.is_playing() && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        EXPECT(src.is_stopped());
    };

    TEST_CASE("a device that plays at real time finishes a sound by itself" + name)
    {
        device dev(null);
        sound snd(make_sine(1000.0f, 0.05f));
        source src;
        src.bind(snd);
        src.play();
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while(src.is_playing() && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        EXPECT(src.is_stopped());
    };

    TEST_CASE("device opens offline and reports itself" + name)
    {
        device dev(offline);
        EXPECT(dev.is_valid());
        EXPECT(dev.get_backend() == backend);
        EXPECT(dev.get_sample_rate() == SAMPLE_RATE);
        EXPECT(dev.get_channels() == CHANNELS);
        EXPECT(dev.is_connected());
    };

    TEST_CASE("only one device opens at a time, and another can open after it" + name)
    {
        {
            device dev(offline);
            EXPECT_THROWS(device second(offline));
        }
        device again(offline);
        EXPECT(again.is_valid());
    };

    TEST_CASE("nothing plays without a device" + name)
    {
        EXPECT_THROWS(source{});
        EXPECT_THROWS(listener{});
        EXPECT_THROWS(effect{});
    };

    TEST_CASE("audio calls belong to the thread that opened the device" + name)
    {
        device dev(offline);
        bool has_thrown = false;
        std::thread other(
            [&has_thrown]()
            {
                try
                {
                    source src;
                }
                catch(const audio::exception&)
                {
                    has_thrown = true;
                }
            });
        other.join();
        EXPECT(has_thrown);
    };

    TEST_CASE("a sound needs no device until it plays" + name)
    {
        sound snd(make_sine(1000.0f, 0.1f));
        EXPECT(snd.is_valid());
        EXPECT(snd.get_info().channels == 1);
        device dev(offline);
        source src;
        src.bind(snd);
        src.play();
        EXPECT(peak(render(dev, 0.05f, 0.01f).left) > 0.1f);
    };

    TEST_CASE("an unknown device does not open" + name)
    {
        device_config unknown = null;
        unknown.id = "no such device";
        EXPECT_THROWS(device dev(unknown));
    };

    TEST_CASE("every source state" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 0.5f));
        source src;
        EXPECT(get_state_name(src) == "initial");

        src.bind(snd);
        EXPECT(src.has_bound_sound());
        EXPECT(get_state_name(src) == "initial");
        EXPECT(is_near(float(src.get_playback_duration().count()), 0.5f, 0.001f));

        src.pause();
        EXPECT(get_state_name(src) == "initial");

        src.play();
        EXPECT(get_state_name(src) == "playing");
        render(dev, 0.1f);
        EXPECT(is_near(float(src.get_playback_position().count()), 0.1f, POSITION_TOLERANCE));

        src.pause();
        EXPECT(get_state_name(src) == "paused");
        const auto paused_at = float(src.get_playback_position().count());
        render(dev, 0.1f);
        EXPECT(is_near(float(src.get_playback_position().count()), paused_at, 0.001f));
        EXPECT(rms(render(dev, 0.05f).left) == 0.0f);

        src.play();
        EXPECT(get_state_name(src) == "playing");
        render(dev, 0.05f);
        EXPECT(is_near(float(src.get_playback_position().count()), paused_at + 0.05f, POSITION_TOLERANCE));

        src.resume();
        EXPECT(get_state_name(src) == "playing");
        render(dev, 0.02f);
        EXPECT(float(src.get_playback_position().count()) < 0.05f);

        src.stop();
        EXPECT(get_state_name(src) == "stopped");
        EXPECT(is_near(float(src.get_playback_position().count()), 0.0f, 0.001f));
        EXPECT(rms(render(dev, 0.05f, 0.02f).left) == 0.0f);

        src.play();
        EXPECT(get_state_name(src) == "playing");
        render(dev, 0.02f);
        EXPECT(float(src.get_playback_position().count()) < 0.05f);

        render(dev, 0.6f);
        EXPECT(get_state_name(src) == "stopped");
        EXPECT(is_near(float(src.get_playback_position().count()), 0.0f, 0.001f));

        src.play();
        EXPECT(get_state_name(src) == "playing");

        src.unbind();
        EXPECT(!src.has_bound_sound());
    };

    TEST_CASE("play on a playing source starts it over" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 1.0f));
        source src;
        src.bind(snd);
        src.play();
        render(dev, 0.3f);
        src.play();
        render(dev, 0.02f);
        EXPECT(get_state_name(src) == "playing");
        EXPECT(float(src.get_playback_position().count()) < 0.1f);
    };

    TEST_CASE("binding again starts over and a source without a sound goes to stopped" + name)
    {
        device dev(offline);
        sound first(make_sine(1000.0f, 1.0f));
        sound second(make_sine(2000.0f, 1.0f));
        source src;
        src.play();
        EXPECT(get_state_name(src) == "stopped");

        src.bind(first);
        src.play();
        render(dev, 0.2f);
        src.bind(second);
        EXPECT(get_state_name(src) != "playing");
        EXPECT(src.get_bound_sound_uid() == second.uid());
        src.play();
        const auto output = render(dev, 0.1f, 0.02f);
        EXPECT(level_at(output.left, 2000.0f) > 10.0f * level_at(output.left, 1000.0f));
    };

    TEST_CASE("properties set before a sound is bound still apply" + name)
    {
        device dev(offline);
        listener lis;
        face_forward(lis);
        sound snd(make_sine(1000.0f, 1.0f));
        source src;
        src.set_volume(0.25f);
        src.set_loop(true);
        src.set_position({{5.0f, 0.0f, 0.0f}});
        src.set_distance(1.0f, 100.0f);
        src.bind(snd);
        EXPECT(src.is_looping());
        EXPECT(is_near(src.get_volume(), 0.25f, 1e-5f));
        src.play();
        const auto output = render(dev, 0.1f, 0.02f);
        EXPECT(rms(output.right) > 10.0f * rms(output.left));
        // 0.5 amplitude at a quarter volume, 4 metres down a 99 metre fall, panned hard right.
        EXPECT(is_near(peak(output.right), 0.5f * 0.25f * (1.0f - 4.0f / 99.0f), 0.01f));
    };

    TEST_CASE("seek starts where it was set, and shows once the sound runs" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 1.0f));
        source src;
        src.bind(snd);
        src.set_playback_position(duration_t(0.5));
        EXPECT(is_near(float(src.get_playback_position().count()), 0.0f, 0.001f));
        src.play();
        render(dev, 0.1f);
        EXPECT(is_near(float(src.get_playback_position().count()), 0.6f, POSITION_TOLERANCE));
        src.set_playback_position(duration_t(0.25));
        EXPECT(is_near(float(src.get_playback_position().count()), 0.25f, 0.001f));
        render(dev, 0.1f);
        EXPECT(is_near(float(src.get_playback_position().count()), 0.35f, POSITION_TOLERANCE));
    };

    TEST_CASE("a source stopped and sought starts from there" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 1.0f));
        source src;
        src.bind(snd);
        src.play();
        render(dev, 0.1f);
        src.stop();
        src.set_playback_position(duration_t(0.5));
        EXPECT(is_near(float(src.get_playback_position().count()), 0.0f, 0.001f));
        src.play();
        render(dev, 0.1f);
        EXPECT(is_near(float(src.get_playback_position().count()), 0.6f, POSITION_TOLERANCE));
    };

    TEST_CASE("a loop wraps until it is told to stop looping" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 0.2f));
        source src;
        src.bind(snd);
        src.set_loop(true);
        src.play();
        render(dev, 0.55f);
        EXPECT(src.is_playing());
        EXPECT(float(src.get_playback_position().count()) < 0.2f);
        EXPECT(rms(render(dev, 0.1f).left) > 0.05f);

        src.set_loop(false);
        EXPECT(!src.is_looping());
        render(dev, 0.3f);
        EXPECT(src.is_stopped());
    };

    TEST_CASE("stop turns looping off" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 0.2f));
        source src;
        src.bind(snd);
        src.set_loop(true);
        src.play();
        render(dev, 0.05f);
        src.stop();
        EXPECT(!src.is_looping());
    };

    TEST_CASE("a sound plays to its last sample" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 0.25f));
        source src;
        src.bind(snd);
        src.play();
        const auto output = render(dev, 0.5f);
        // OpenAL starts a little late: never short of the end, and at most a mix block past it.
        EXPECT(get_played_seconds(output) >= 0.249f);
        EXPECT(get_played_seconds(output) <= 0.25f + MAX_END_DELAY);
        EXPECT(src.is_stopped());
    };

    TEST_CASE("a clip keeps its pitch and length at its own rate" + name)
    {
        const std::uint32_t rates[] = {8000, 11025, 22050, 44100, 48000};
        for(const auto rate : rates)
        {
            device dev(offline);
            sound snd(make_sine(1000.0f, 0.5f, rate));
            source src;
            src.bind(snd);
            src.play();
            const auto output = render(dev, 0.7f);
            EXPECT(get_played_seconds(output) >= 0.495f);
            EXPECT(get_played_seconds(output) <= 0.5f + MAX_END_DELAY);
            const std::vector<float> middle(output.left.begin() + SAMPLE_RATE / 10, output.left.begin() + SAMPLE_RATE * 4 / 10);
            EXPECT(level_at(middle, 1000.0f) > 0.25f);
            EXPECT(level_at(middle, 1100.0f) < 0.02f);
        }
    };

    TEST_CASE("pitch changes frequency and length" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 0.5f));
        source src;
        src.bind(snd);
        src.set_pitch(2.0f);
        EXPECT(is_near(src.get_pitch(), 2.0f, 1e-5f));
        src.play();
        const auto output = render(dev, 0.4f);
        EXPECT(is_near(get_played_seconds(output), 0.25f, 0.01f));
        const std::vector<float> middle(output.left.begin() + SAMPLE_RATE / 20, output.left.begin() + SAMPLE_RATE / 5);
        EXPECT(level_at(middle, 2000.0f) > 0.25f);
        EXPECT(level_at(middle, 1000.0f) < 0.02f);
    };

    TEST_CASE("pitch zero holds a sound where it is" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 0.5f));
        source src;
        src.bind(snd);
        src.set_pitch(0.0f);
        src.play();
        render(dev, 0.1f);
        EXPECT(src.is_playing());
        EXPECT(float(src.get_playback_position().count()) < 0.01f);
        src.set_pitch(1.0f);
        render(dev, 0.1f);
        EXPECT(float(src.get_playback_position().count()) > 0.05f);
    };

    TEST_CASE("mute keeps the volume and silences the sound" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 1.0f));
        source src;
        src.bind(snd);
        src.set_loop(true);
        src.set_volume(0.5f);
        src.play();
        const float loud = rms(render(dev, 0.1f, 0.05f).left);
        src.mute();
        EXPECT(src.is_muted());
        EXPECT(is_near(src.get_volume(), 0.5f, 1e-5f));
        EXPECT(rms(render(dev, 0.1f, 0.05f).left) < 1e-4f);
        src.set_volume(0.25f);
        EXPECT(is_near(src.get_volume(), 0.25f, 1e-5f));
        EXPECT(rms(render(dev, 0.1f, 0.05f).left) < 1e-4f);
        src.unmute();
        EXPECT(!src.is_muted());
        EXPECT(is_near(rms(render(dev, 0.1f, 0.05f).left), loud * 0.5f, 0.01f));
    };

    TEST_CASE("a sound that goes away takes its sources' binds with it" + name)
    {
        device dev(offline);
        source src;
        {
            sound snd(make_sine(1000.0f, 1.0f));
            src.bind(snd);
            src.play();
            render(dev, 0.05f);
        }
        EXPECT(!src.has_bound_sound());
        EXPECT(rms(render(dev, 0.05f).left) == 0.0f);
    };

    TEST_CASE("two sources play one sound on their own" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 1.0f));
        source first;
        source second;
        first.bind(snd);
        second.bind(snd);
        first.play();
        render(dev, 0.2f);
        second.play();
        render(dev, 0.05f);
        EXPECT(is_near(float(first.get_playback_position().count()), 0.25f, POSITION_TOLERANCE));
        EXPECT(is_near(float(second.get_playback_position().count()), 0.05f, POSITION_TOLERANCE));
    };

    TEST_CASE("a sound in front is louder than one behind, and right is on the right" + name)
    {
        // Left-handed: facing +z the right is +x, and facing +x it is -z.
        const listener_pose poses[] = {{{{0.0f, 0.0f, 1.0f}}, {{0.0f, 0.0f, 5.0f}}, {{5.0f, 0.0f, 0.0f}}},
                                       {{{0.0f, 0.0f, -1.0f}}, {{0.0f, 0.0f, -5.0f}}, {{-5.0f, 0.0f, 0.0f}}},
                                       {{{1.0f, 0.0f, 0.0f}}, {{5.0f, 0.0f, 0.0f}}, {{0.0f, 0.0f, -5.0f}}}};
        for(const auto& pose : poses)
        {
            expect_heard_in_place(backend, pose, false);
        }
    };

    TEST_CASE("a source relative to the listener turns with it" + name)
    {
        // The same relative positions, wherever the listener faces.
        const float3 facings[] = {{{0.0f, 0.0f, 1.0f}}, {{0.0f, 0.0f, -1.0f}}, {{1.0f, 0.0f, 0.0f}}};
        for(const auto& forward : facings)
        {
            expect_heard_in_place(backend, {forward, {{0.0f, 0.0f, 5.0f}}, {{5.0f, 0.0f, 0.0f}}}, true);
        }
    };

    TEST_CASE("a moved source keeps playing" + name)
    {
        device dev(offline);
        sound snd(make_sine(1000.0f, 1.0f));
        source first;
        first.bind(snd);
        first.set_loop(true);
        first.play();
        source moved(std::move(first));
        EXPECT(moved.is_playing());
        EXPECT(moved.has_bound_sound());
        EXPECT(!first.is_valid());
        EXPECT(rms(render(dev, 0.05f, 0.01f).left) > 0.05f);
    };
}

} // namespace test
