# Tutorial: HRTF sound (OpenAL Soft)

HRTF makes 3D sounds sound positioned around your head on headphones. bf2cebase uses OpenAL Soft for it.
The full technical description is in [`docs/openal-soft-hrtf.md`](../openal-soft-hrtf.md). This page is the short path.
HRTF is a client-side choice. It does not change what a server sends.

## Set it up (Windows x64 client)

1. Get the 64-bit `soft_oal.dll` of OpenAL Soft 1.25.2, from the official binary package (`bin\Win64`) or from
   the release package of bf2cebase. Copy it next to the x64 `BF2.exe` **twice**: as `BF2OpenAL.dll` and as `OpenAL32.dll`.
   A 32-bit DLL cannot load into the 64-bit client.
2. Put a file `alsoft.ini` next to `BF2.exe`:

   ```ini
   [general]
   channels = stereo
   stereo-mode = headphones
   stereo-encoding = hrtf
   ```

   The release package already has this file. Delete it if you listen on loudspeakers.
3. Start the client. In the audio options pick **Creative X-Fi with EAX** and the quality **Ultra High**.
   Only this entry accepts `OpenAL32.dll` and allows Ultra High. "Software Audio" and "Hardware Audio" also run
   on OpenAL Soft through `BF2OpenAL.dll`, but stop at High quality.
4. Restart the client after changing the audio options.

## Music and 2D sounds

`openbf2.audio.directChannels 1` (default) sends music and stereo 2D sounds straight to your two channels,
so they are not filtered like 3D sounds. Set it to 0 to compare. It has no effect without OpenAL Soft.
Put the line in `openbf2-clientsettings.con` to keep the choice
(see the [settings tutorial](tutorial-settings-files.md)).

## Check that HRTF is on

Set `ALSOFT_LOGLEVEL=3` and `ALSOFT_LOGFILE=<path>` before you start the client. The log should contain
`Full HRTF rendering enabled`. No log file means OpenAL Soft was not loaded: the game folder's retail
`BF2OpenAL.dll` was used, or `OpenAL32.dll` is missing while Creative X-Fi is selected.

## Wrong output device

OpenAL Soft plays on the Windows default playback device. Set your headphones as the default device, or give
`BF2.exe` the headphones in the Windows volume mixer.

## Known issue

A grenade or radio shout may repeat without a pause (seen once, with Creative EAX, Ultra High). The cause is
not found. If you see it, write down the sound and the time.
