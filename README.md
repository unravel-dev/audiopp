![windows](https://github.com/unravel-dev/audiopp/actions/workflows/windows.yml/badge.svg)
![linux](https://github.com/unravel-dev/audiopp/actions/workflows/linux.yml/badge.svg)
![macos](https://github.com/unravel-dev/audiopp/actions/workflows/macos.yml/badge.svg)

## audiopp c++14 cross-platform audio library
- Supports loading of .wav/.ogg/.mp3/.flac formats
- Supports 3d sounds
- Plays through OpenAL Soft or miniaudio, chosen when the device opens
- The same effects on both: reverb, echo, chorus, flanger, distortion, ring modulator, equalizer

### Backends

Both backends are built by default. A device uses the default one unless it is asked for another:

```c++
audio::device_config config;
config.backend = audio::backend_type::miniaudio;
audio::device device(config);
```

| CMake option | Default | |
|---|---|---|
| `AUDIOPP_WITH_OPENAL` | `ON` | Build the OpenAL Soft backend |
| `AUDIOPP_WITH_MINIAUDIO` | `ON` | Build the miniaudio backend |
| `AUDIOPP_DEFAULT_BACKEND` | `openal` | The backend a device opens with when nothing else is asked for |

The backends are held to each other by `audiopp_test`: pan, distance, filters, pitch and every effect are rendered
offline on both and compared. What only one of them has:

- HRTF is OpenAL only.
- OpenAL Soft is under the LGPL and linked statically; miniaudio is public domain.

`--bench` and `--bench-realtime` on `audiopp_test` measure the two side by side.

### Effects

An effect is made from its settings, and a source sends to up to three of them, each with its own gain and filter:

```c++
audio::reverb_settings settings;
settings.decay_time = 3.0f;
audio::effect reverb(settings);

audio::effect_send send;
send.gain = 0.5f;
source.add_effect(reverb, send);
```

### Example


```c++
int main()
{
    // Load the sound data. This can also be done on seperate threads.
    std::string err;
    audio::sound_data data;
    if(!audio::load_from_file("some_sample.wav", data, err))
    {
        audio::error() << "Failed to load sound data : " << err;
        return -1;
    }
    
    // initialize the audio device
    audio::device device;
    
    // create a listener. There can only be one listener
    // per application. 
    audio::listener listener;
    
    // adjust listener properties (optional)
    listener.set_volume(0.8f);
    // 3d positioning only work with mono sounds
    // so if you want this functionality make sure you
    // play a mono sound
    listener.set_position({0, 0, 0});
    
    // create the sound from the sound data
    audio::sound sound(std::move(data));

    // create a source
    audio::source source;
    
    // adjust source properties (optional)
    source.set_volume(0.8f);
    source.set_pitch(1.0f);
    // 3d positioning only work with mono sounds
    // so if you want this functionality make sure you
    // play a mono sound
    source.set_position({0, 0, 0});

    // bind the sound to the source
    source.bind(sound);
    // play it
    source.play();
    while(source.is_playing())
    {
        std::this_thread::sleep_for(1667us);
    }
    
    return 0;
}
```
