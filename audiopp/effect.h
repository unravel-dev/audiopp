#pragma once

#include <memory>

namespace audio
{

namespace detail
{
class effect_impl;
}

//-----------------------------------------------------------------------------
/// Shapes the sound passing through it, as two shelves over a gain. A low-pass
/// is a lowered gain_high, a high-pass a lowered gain_low, and muffling a sound
/// behind a wall is both with a lowered gain.
//-----------------------------------------------------------------------------
struct filter_settings
{
    /// Gain of the whole sound, 0..1.
    float gain{1.0f};

    /// Gain at 250 Hz, falling further below it, 0..1.
    float gain_low{1.0f};

    /// Gain at 5 kHz, falling further above it, 0..1.
    float gain_high{1.0f};
};

//-----------------------------------------------------------------------------
/// How much of a source reaches an effect, on top of the source's volume and
/// distance attenuation.
//-----------------------------------------------------------------------------
struct effect_send
{
    /// Gain of the sound sent, 0..1.
    float gain{1.0f};

    /// What shapes the sound sent, leaving the sound the source plays directly alone.
    filter_settings filter{};
};

//-----------------------------------------------------------------------------
/// The tone an effect's oscillator makes.
//-----------------------------------------------------------------------------
enum class effect_waveform
{
    sinusoid,
    triangle,
    /// Ring modulator only.
    sawtooth,
    /// Ring modulator only.
    square
};

//-----------------------------------------------------------------------------
/// The sound of a room: reflections off its nearest walls, then a tail that dies
/// away. The defaults are a generic room.
//-----------------------------------------------------------------------------
struct reverb_settings
{
    /// How tightly the tail is packed, 0..1. Lower reads as a smaller, sparser room.
    float density{1.0f};

    /// How evenly the tail spreads, 0..1. Lower leaves it grainier.
    float diffusion{1.0f};

    /// Gain of everything the room adds, 0..1.
    float gain{0.32f};

    /// Gain at 5 kHz, falling further above it, of everything the room adds, 0..1.
    float gain_high{0.89f};

    /// Seconds for the tail to fall by 60 dB, 0.1..20.
    float decay_time{1.49f};

    /// How fast high frequencies die relative to the rest, 0.1..2. Below 1 they die first.
    float decay_high_ratio{0.83f};

    /// Gain of the reflections, 0..3.16.
    float reflections_gain{0.05f};

    /// Seconds before the reflections, 0..0.3.
    float reflections_delay{0.007f};

    /// Gain of the tail, 0..10.
    float late_gain{1.26f};

    /// Seconds from the reflections to the tail, 0..0.1.
    float late_delay{0.011f};
};

//-----------------------------------------------------------------------------
/// Repeats of the sound that fade away.
//-----------------------------------------------------------------------------
struct echo_settings
{
    /// Seconds before the first repeat, 0..0.207.
    float delay{0.1f};

    /// Seconds from the first repeat to the second, 0..0.404.
    float second_delay{0.1f};

    /// How much high frequency each pass loses, 0..0.99.
    float damping{0.5f};

    /// Gain of each pass, 0..1.
    float feedback{0.5f};

    /// Where the repeats sit: at 1 the first plays left and the second right, at -1 the
    /// other way round, at 0 both play in the center.
    float spread{-1.0f};
};

//-----------------------------------------------------------------------------
/// Thickens a sound with copies that drift slightly in time.
//-----------------------------------------------------------------------------
struct chorus_settings
{
    /// The drift's shape: sinusoid or triangle.
    effect_waveform waveform{effect_waveform::triangle};

    /// Degrees between the left and right drift, -180..180.
    int phase{90};

    /// Drifts per second, 0..10.
    float rate{1.1f};

    /// How far it drifts, as a share of delay, 0..1.
    float depth{0.1f};

    /// Gain fed back through the copies, -1..1.
    float feedback{0.25f};

    /// Seconds the copies sit behind the sound, 0..0.016.
    float delay{0.016f};
};

//-----------------------------------------------------------------------------
/// The sweeping, metallic sound of a very short drifting copy.
//-----------------------------------------------------------------------------
struct flanger_settings
{
    /// The drift's shape: sinusoid or triangle.
    effect_waveform waveform{effect_waveform::triangle};

    /// Degrees between the left and right drift, -180..180.
    int phase{0};

    /// Drifts per second, 0..10.
    float rate{0.27f};

    /// How far it drifts, as a share of delay, 0..1.
    float depth{1.0f};

    /// Gain fed back through the copy, -1..1.
    float feedback{-0.5f};

    /// Seconds the copy sits behind the sound, 0..0.004.
    float delay{0.002f};
};

//-----------------------------------------------------------------------------
/// Overdrives the sound.
//-----------------------------------------------------------------------------
struct distortion_settings
{
    /// How hard it clips, 0..1.
    float edge{0.2f};

    /// Gain of the result, 0.01..1.
    float gain{0.05f};

    /// Hertz above which the sound is cut before clipping, 80..24000.
    float lowpass_cutoff{8000.0f};

    /// Center of the band kept after clipping, in hertz, 80..24000.
    float band_center{3600.0f};

    /// Width of the band kept after clipping, in hertz, 80..24000.
    float band_width{3600.0f};
};

//-----------------------------------------------------------------------------
/// Multiplies the sound by a tone, for robots and radios.
//-----------------------------------------------------------------------------
struct ring_modulator_settings
{
    /// The tone's shape: sinusoid, sawtooth or square.
    effect_waveform waveform{effect_waveform::sinusoid};

    /// The tone's frequency, in hertz, 0..8000.
    float frequency{440.0f};

    /// Hertz below which the sound is cut first, 0..24000.
    float highpass_cutoff{800.0f};
};

//-----------------------------------------------------------------------------
/// Four tone controls: a low shelf, two peaks and a high shelf.
//-----------------------------------------------------------------------------
struct equalizer_settings
{
    /// Gain below low_cutoff, 0.126..7.943.
    float low_gain{1.0f};

    /// In hertz, 50..800.
    float low_cutoff{200.0f};

    /// Gain around mid1_center, 0.126..7.943.
    float mid1_gain{1.0f};

    /// In hertz, 200..3000.
    float mid1_center{500.0f};

    /// In octaves, 0.01..1.
    float mid1_width{1.0f};

    /// Gain around mid2_center, 0.126..7.943.
    float mid2_gain{1.0f};

    /// In hertz, 1000..8000.
    float mid2_center{3000.0f};

    /// In octaves, 0.01..1.
    float mid2_width{1.0f};

    /// Gain above high_cutoff, 0.126..7.943.
    float high_gain{1.0f};

    /// In hertz, 4000..16000.
    float high_cutoff{6000.0f};
};

//-----------------------------------------------------------------------------
/// Which settings an effect holds.
//-----------------------------------------------------------------------------
enum class effect_type
{
    none,
    reverb,
    echo,
    chorus,
    flanger,
    distortion,
    ring_modulator,
    equalizer
};

//-----------------------------------------------------------------------------
/// A process any number of sources send sound to, which then plays alongside
/// what they play directly. Its tail rings on after they stop. It belongs to the
/// open device and needs one to be created; a source's send ends when the effect
/// goes away, and an effect's settings can change at any time.
//-----------------------------------------------------------------------------
class effect
{
public:
    //-----------------------------------------------------------------------------
    /// Creates an effect that adds nothing until it is given settings.
    //-----------------------------------------------------------------------------
    effect();
    explicit effect(const reverb_settings& settings);
    explicit effect(const echo_settings& settings);
    explicit effect(const chorus_settings& settings);
    explicit effect(const flanger_settings& settings);
    explicit effect(const distortion_settings& settings);
    explicit effect(const ring_modulator_settings& settings);
    explicit effect(const equalizer_settings& settings);
    ~effect();

    effect(effect&& rhs) noexcept;
    effect& operator=(effect&& rhs) noexcept;
    effect(const effect& rhs) = delete;
    effect& operator=(const effect& rhs) = delete;

    //-----------------------------------------------------------------------------
    /// Sets what the effect does. The same type keeps its tail; another starts over.
    //-----------------------------------------------------------------------------
    void set(const reverb_settings& settings);
    void set(const echo_settings& settings);
    void set(const chorus_settings& settings);
    void set(const flanger_settings& settings);
    void set(const distortion_settings& settings);
    void set(const ring_modulator_settings& settings);
    void set(const equalizer_settings& settings);

    //-----------------------------------------------------------------------------
    /// Gets which settings the effect holds.
    //-----------------------------------------------------------------------------
    auto get_type() const -> effect_type;

    //-----------------------------------------------------------------------------
    /// Sets the gain of everything the effect adds, 0..1.
    //-----------------------------------------------------------------------------
    void set_gain(float gain);

    //-----------------------------------------------------------------------------
    /// Gets the gain of everything the effect adds.
    //-----------------------------------------------------------------------------
    auto get_gain() const -> float;

    //-----------------------------------------------------------------------------
    /// Checks whether the effect is usable.
    //-----------------------------------------------------------------------------
    auto is_valid() const -> bool;

private:
    friend class source;

    /// pimpl idiom
    std::unique_ptr<detail::effect_impl> impl_;
};
} // namespace audio
