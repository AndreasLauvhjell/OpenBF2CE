# OpenAL Soft and HRTF

Branch: `base/rf/improvement/openal-soft-hrtf`. Built on kr4uzi `f8cd6928e`.

The client can use OpenAL Soft as `BF2OpenAL.dll` (and as `OpenAL32.dll` for the Creative X-Fi setting) instead of the retail Creative wrapper. With OpenAL Soft's HRTF mode, 3D sounds are rendered for headphones. This branch adds the direct-channels path: music and 2D sounds skip HRTF so they are not filtered like 3D sounds. The live switch is `openbf2.audio.directChannels 0|1` (default 1, OpenAL Soft only). The guide `docs/openal-soft-hrtf.md` describes the providers and the setup step by step. Nothing is sent over the network.

**What you must do.** Put OpenAL Soft 1.25.2 (64-bit `soft_oal.dll`) in the client folder as `BF2OpenAL.dll` and `OpenAL32.dll`, put an `alsoft.ini` with `stereo-encoding = hrtf` beside it, and pick Creative X-Fi with EAX in the audio options. Details: `docs/openal-soft-hrtf.md`. It carries `base/rf/improvement/client-console-object` as its first commit.
