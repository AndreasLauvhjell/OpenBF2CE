# OpenAL Soft and HRTF audio

This guide describes an optional local audio setup for the rebuilt Windows client: the OpenAL Soft
`BF2OpenAL.dll` with HRTF rendering for headphones. HRTF and the direct-channels path below are
`[CHOSEN, not recovered]` policy, not retail behaviour.

## Which OpenAL the client loads

`OpenALProvider` (`Code/BF2/Sound/SoundEngine/OpenALProvider.cpp`) maps the Audio.con provider
and EAX setting to one of seven provider rows:

| Audio.con provider | EAX | Provider row | Library and device |
| --- | --- | --- | --- |
| `software` | on/off | Software Audio (+ EAX) | `BF2OpenAL.dll`, device `DirectSound` |
| `hardware` | on/off | Hardware Audio (+ EAX) | `BF2OpenAL.dll`, device `DirectSound3D` |
| `creative` | on/off | System OpenAL (+ EAX) | `OpenAL32.dll`, default device |

The Windows client packages ship OpenAL Soft as `BF2OpenAL.dll` beside `BF2.exe`
([OpenAL Soft in the Windows clients](ci-releases.md#openal-soft-in-the-windows-clients)).
`LoadLibrary` searches the executable's directory first, so that copy takes precedence over the
retail Creative wrapper in the game directory. OpenAL Soft treats the legacy device names
`DirectSound`, `DirectSound3D` and `MMSYSTEM` as its default device, and it implements the EAX
extensions, so the `software` and `hardware` rows both run on OpenAL Soft with EAX available.

The `creative` row (shown as Creative X-Fi) loads `OpenAL32.dll` instead and accepts it only when
it reports `EAX5.0`, unless `AudioSettings.setAlwaysAllowSystemOpenAL 1` is set. OpenAL Soft
1.25.2 reports `EAX5.0`, so the same DLL staged a second time as `OpenAL32.dll` passes. Only
`creative` allows the Ultra High sound quality (128 voices, no culling): `AudioSettings` lowers
Ultra High to High on every other provider.

Use **Creative X-Fi + EAX** (`creative`, EAX on) with both names staged. Software Audio and
Hardware Audio also run on OpenAL Soft through `BF2OpenAL.dll`, but stop at High. Without
`OpenAL32.dll`, selecting Creative X-Fi fails to open, and the menu reports that the sound hardware
is incompatible with the selected settings.

An empty or unknown provider name in Audio.con selects Software Audio when EAX is on (and fails
to apply when it is off), and the options menu then shows the untranslated key `AUDIOSETTINGS_`
because it localises `AUDIOSETTINGS_<provider>`.

## Setup

1. Put OpenAL Soft next to the rebuilt `BF2.exe` under both names, `BF2OpenAL.dll` and
   `OpenAL32.dll`. A local CMake build does not stage it. Either run
   `Code/Build/build_openal_soft.py` with `--client-dir` for `BF2OpenAL.dll` (see
   [OpenAL Soft in the Windows clients](ci-releases.md#openal-soft-in-the-windows-clients)) and
   copy that file to `OpenAL32.dll`, or copy `soft_oal.dll` from the official 1.25.2 binary
   package to both names. Use `bin\Win32` for the x86 client and `bin\Win64` for the x64 client.
2. Put an `alsoft.ini` next to `BF2.exe`, or point `ALSOFT_CONF` at one:

   ```ini
   [general]
   stereo-encoding = hrtf
   ```

3. Select Creative X-Fi with EAX and the Ultra High quality in the audio options, and restart the
   client.

OpenAL Soft also reads `%AppData%\alsoft.ini`; the file next to the executable is read after it
and overrides it.

### x64 client

The x64 client uses the same file names, so it needs no source change: put the 64-bit
`soft_oal.dll` (`bin\Win64`) next to the x64 `BF2.exe` as both `BF2OpenAL.dll` and
`OpenAL32.dll`, with the same `alsoft.ini`. As on x86, Ultra High needs Creative X-Fi with EAX.

An x64 process cannot load a 32-bit DLL, so neither the game directory's retail `BF2OpenAL.dll`
nor a 32-bit OpenAL Soft works there. Keep the x86 and x64 output folders separate.

### The HRTF setting

OpenAL Soft renders HRTF only on stereo output. Without a setting it enables HRTF only when the
Windows output device reports headphones; an output that is listed as speakers gets plain stereo
panning, even with headphones plugged in. `stereo-encoding = hrtf` asks for HRTF on stereo output
in both cases. The older `hrtf = true` still works but is deprecated in favour of this key.

This is a listener-side choice. On loudspeakers, HRTF output sounds coloured; remove the file (or
set `stereo-encoding = basic`) for speaker listening.

## Output device

The `creative` row opens the default device, and the `software` and `hardware` rows map to it, so
OpenAL Soft plays on the Windows default playback device. Its WASAPI backend has no configuration
option to choose another device. Set the headphone output as the Windows default, or assign it to
`BF2.exe` in the Windows volume mixer.

## Diagnostics

Set `ALSOFT_LOGLEVEL=3` and `ALSOFT_LOGFILE=<path>` before starting the client. The log shows
the configuration files read, the device opened, the mix format and whether HRTF rendering was
enabled (for example `Full HRTF rendering enabled, using "Built-In HRTF"`). No log file means
OpenAL Soft was never loaded: the game directory's retail `BF2OpenAL.dll` was used, or
`OpenAL32.dll` is missing next to `BF2.exe` while Creative X-Fi is selected.

## Direct channels for music and 2D sources

Under HRTF, OpenAL Soft renders a multi-channel buffer as virtual speakers at ±30 degrees through
the HRTF filters, which makes stereo music and stereo 2D samples sound further away and coloured.
`[CHOSEN, not recovered]`, not in retail (issue pending): when the loaded OpenAL reports
`AL_SOFT_direct_channels`, `OpenALProvider::open` sets `g_directChannelsAvailable` and traces
`AL_SOFT_direct_channels available: Yes`. Then:

- the music thread sets `AL_DIRECT_CHANNELS_SOFT` on its source;
- `OpenALSample::start` sets it on 2D samples and clears it on 3D samples, because sources are
  pooled.

Music and stereo 2D sources play straight to the output channels, while 3D sources keep full HRTF
spatialisation. The property has no effect on mono buffers. The gate is the extension, not HRTF:
every provider row that loads OpenAL Soft, including the packaged default without HRTF, plays
music and stereo 2D sources this way. Without HRTF on stereo output the difference is small,
because the virtual ±30 degree speakers already land on the left and right channels. Creative's
retail `BF2OpenAL.dll` does not report the extension, so the retail provider path never receives
the property.
