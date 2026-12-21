# Tutorial: OpenAL Soft and HRTF

HRTF makes 3D sounds sound positioned around your head on headphones. It is a client-side choice and changes nothing on the server. The longer technical guide is [`docs/openal-soft-hrtf.md`](../openal-soft-hrtf.md).

## Steps (Windows x64 client)

1. Take the 64-bit `soft_oal.dll` of OpenAL Soft 1.25.2 (official binary package, `bin\Win64`). Copy it next to `BF2.exe` twice: as `BF2OpenAL.dll` and as `OpenAL32.dll`. A 32-bit DLL cannot load into the 64-bit client.
2. Create `alsoft.ini` next to `BF2.exe`:

   ```ini
   [general]
   channels = stereo
   stereo-mode = headphones
   stereo-encoding = hrtf
   ```

3. Start the client, open the audio options and choose **Creative X-Fi with EAX** and quality **Ultra High**. Restart the client.

## Settings and defaults

| Setting | Default | Meaning |
| --- | --- | --- |
| `openbf2.audio.directChannels 0\|1` | 1 | Music and stereo 2D sounds play straight to your two channels, so HRTF does not filter them. Only with OpenAL Soft. |
| `ALSOFT_CONF=<path>` (environment) | none | Use another OpenAL Soft settings file. |
| `OPENBF2_DIRECT_CHANNELS=0` (environment) | unset | Same as the command, at start. |

## Turn it off

- HRTF only: delete `alsoft.ini` (or set `stereo-encoding = basic`).
- Direct channels only: `openbf2.audio.directChannels 0`.
- OpenAL Soft entirely: remove the two DLLs (the game falls back to its own DLL, which works with the retail 32-bit setup only).

## Verify that it works

Set `ALSOFT_LOGLEVEL=3` and `ALSOFT_LOGFILE=<path>` and start the client. The log must contain `Full HRTF rendering enabled`. No log file means OpenAL Soft was not loaded. Then listen for the position of footsteps around you.

## Known issues

- OpenAL Soft plays on the Windows default output device. Set your headphones as the default.
- A grenade or radio shout may repeat without a pause (once seen with Creative EAX and Ultra High). Cause not found.
- Only the x64 steps are described here; the x86 client needs the 32-bit DLL **(unverified in this build)**.
