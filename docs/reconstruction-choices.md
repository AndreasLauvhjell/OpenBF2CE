# Reconstruction choices

## Whole-pixel menu glyph origins

`[CHOSEN, not recovered]` [Issue #45](https://github.com/kr4uzi/OpenBF2/issues/45).
Retail RendDX9 lays out glyphs in whole font units (`0x100A4BF0`) and scales their
quads to fractional device positions (`0x100A3DE0`). The rebuilt menu keeps that
layout, advances, measurement, caret and visible text window, but rounds each scaled
glyph origin independently to the nearest whole pixel, with half-pixel ties toward
positive infinity. This keeps atlas sampling at a consistent pixel phase without
accumulating drift along long passwords, digit strings or other unbroken text.

For finite scaled origins in the output integer range, every origin differs from its
unsnapped position by at most half a device pixel, for any run length and scale.
Adjacent spacing changes by less than one device pixel, and increasing origins remain
monotonic. Word boundaries and later glyphs have no influence: extending text leaves
earlier glyphs in place when their layout positions are unchanged. Whole-number scales
keep exact layout origins; scale 1 retains the shipped draw arithmetic. The glyph
widths are unchanged. Equal glyph steps may differ by one pixel from pair to pair:
7-unit glyphs at scale 1.25 give gaps 9 9 8 9. The earlier port's half-device-pixel
bias is retained; retail's half-font-unit bias equals it only at scale 1.
`GlyphPixelSnap.h` gives the bound's
proof; `bf2_glyph_pixel_snap_check` checks every glyph and prefix of equal- and
mixed-width runs of 30, 60 and 200 glyphs, including exact half-pixel steps.

## Uncompressed mipmaps for single-level DXT1 menu pictures

`[CHOSEN, not recovered]` The owner approved an uncompressed destination for this Windows
x64 port path. `Geom/SwiffRender.cpp`'s texture registry uses
`D3DXCreateTextureFromFileInMemoryEx` only with real D3DX on 64-bit Windows, after a
successful image-info query reports DXT1, at most one stored mip level, and width or
height greater than one. It requests A8R8G8B8, managed storage, default dimensions and
filters, and a full mip chain. All other cases retain the simple loader. In particular,
failure of the image-info query still proceeds to that loader and does not introduce a
new failure return or change the later use of image dimensions.

The trigger is Strike at Karkand's `Info/gpm_cq_16_menuMap.png`: despite its extension it
is a 1024x1024 DDS/DXT1 picture with one stored level. Generating the ten missing levels
through the x64 `d3dx9_25.dll` encoder faults at module offset `+0x1667AF`
(`movss xmm0,[r10+rcx*4]`, with `rcx` zero-extended from `0xFFFFFFFF`). Devils Perch's
picture has an identical header and loads successfully; a header match alone does not
explain the fault. The fault does not depend on the game process or on the graphics
device: a minimal program that makes the same four-argument call on this file in a fresh
process (default floating-point control state) faults at the same offset with a hardware
device and with Direct3D's null reference device, while the Devils Perch file loads there
and the 32-bit library loads both files (eleven DXT1 levels). The workaround avoids the
64-bit library's DXT1 encoding.

Retail RendDX9 calls the image-info helper at `0x101BA291`, ignores its result, then calls
the four-argument loader at `0x101BA29C..0x101BA2A0` through `0x101C4AD4`
(IAT `0x101DB4B4`). That loader generates the full chain in the source format where
supported. The deliberate difference is the uncompressed destination format: a
1024x1024 full chain occupies about 5.3 MiB rather than 0.7 MiB in DXT1, excluding
driver overhead. Filtered pixels can differ because the generated levels are no longer
recompressed to DXT1; the top level can differ slightly too, because D3DX decodes it once
instead of the graphics hardware sampling DXT1 blocks. Dimensions, ownership and the
full-chain request stay the same.
There is no protocol or file-format change. 32-bit Windows, graphics seam builds,
macOS and Linux are unaffected.

The pure selection rule lives in `Geom/SwiffTextureLoadPolicy.h` and is checked without
Direct3D by `bf2_swiff_texture_load_policy_check`, registered with CTest and the Windows
`bf2_run_checks` target; it passes on Windows x86 and x64. Validated on Windows x64 with
the real D3DX: without this choice the client ends at `d3dx9_25.dll+0x1667AF` while
loading Strike at Karkand (16 players); with it the level loads, the client joins and a
soldier spawns. The x86 import table is unchanged.

Still exposed, because the cause inside the library is unknown and none of these has been
observed to fault:

- single-level DXT3 and DXT5 pictures through the same loader;
- DXT1 pictures that store more than one level but not the full chain: their missing levels
  are still generated through the retail call;
- texture atlas regeneration from loose source pictures and other renderer loads through
  `D3DXCreateTextureFromFileExA` with a full mip chain; normal play loads cached atlases.

Tracked in [issue 88](https://github.com/kr4uzi/OpenBF2/issues/88).

## Native light perspective arithmetic

Windows keeps the original library call (the seam build, `BF2_GFX_SEAM=ON`, replays it as the other subset platforms do); the accepted measurement and decision are recorded under [Windows light perspective library](native-client-numerics.md#windows-light-perspective-library).

## Stereo sources stay out of the EAX room in the bundled OpenAL Soft

`[CHOSEN, not recovered]` [Issue 82](https://github.com/kr4uzi/OpenBF2/issues/82). This is a
property of the replaced library, not a departure from the game's calls: BF2.exe and
BF2Audio.dll make exactly the retail calls, and the change restores, inside the library that
replaces retail's, what the original library did.

Retail plays through Creative's OpenAL, shipped as `BF2OpenAL.dll`. That library never sends a
source whose buffer format is anything other than 16-bit mono to the EAX environment:

- its software mixer marks such a source (`0x1001B110` sets the flag at source `+0x504` for
  every format other than 16-bit mono), and the per-source gain routine `0x100464D0` then sets
  that source's Room and RoomHF to -10000 mB before it computes the reverb send;
- its hardware path (`0x1001B110`) plays such a source as a 2D DirectSound buffer, without 3D
  control, and on EAX 4/5 drivers sets its active FX slots to none.

The Windows clients cannot load that 32-bit library and ship OpenAL Soft 1.25.2 with
`ALSOFT_EAX=ON` instead ([OpenAL Soft in the Windows clients](ci-releases.md#openal-soft-in-the-windows-clients)).
In legacy EAX mode OpenAL Soft sends every source, stereo included, to FX slot 0. The menu
music is a stereo stream on a plain source (BF2Audio `0x1000FB20`), and the in-game menu starts
it while the game runs (`0x4033B0` calls the music player's state change `0x7E1B70`) with the
listener's EAX room still set from the player's position (`0x7DEE40`, `0x100154E0`,
`0x100114E0`). Indoors the music therefore picked up the room's reverb, which retail never did.

`Code/Build/openal-soft-patches/0001-eax-no-sends-for-multichannel-sources.patch` gives OpenAL
Soft the rule for every sound the game plays: once the context's EAX state is in use, a voice
that is not mono keeps no auxiliary send. The game only creates 16-bit mono and 16-bit stereo
buffers (`OpenALSample.cpp`, `SoundFile.cpp`; the music streams 16-bit stereo), so "not mono"
and retail's "not 16-bit mono" select the same sounds; they would differ only for 8-bit or
float mono, which the patch leaves in the EAX room. The direct path is unchanged, as in
Creative's library. Unaffected: mono sources, programs that never make an EAX call, macOS
(Apple's OpenAL has no EAX, so no EAX reverb is applied at all), and Linux (the bundled and the
usual system OpenAL Soft are built without EAX, the library's default off Windows). A Linux
OpenAL Soft built with EAX would still reverberate stereo sources; it is not patched.

`bf2_openal_eax_stereo_check` verifies the staged library without an audio device: under an
indoor EAX room a mono source keeps a reverb tail and a stereo source has none. Measured with
clang builds of 1.25.2 with EAX: unpatched, the stereo tail is 0.118 (the check fails);
patched, it is 0 while the mono tail stays 0.107.

On Windows the repository script builds the patched library with MSVC for both architectures and
the check passes on both (mono tail 0.107, stereo tail 0). Not yet verified by ear in the client.

## Mod restarts refuse option-shaped folder names

`[CHOSEN, not recovered]` Listed as a retail fix:
[A mod restart refuses a mod path that carries a command-line option](retail-fixes.md#a-mod-restart-refuses-a-mod-path-that-carries-a-command-line-option).
Retail BF2.exe `0x403E40` / `0x404010` joins the mod path
unchecked into the restart command line, without quotes. This project also carries
its online-provider option across a restart. An option embedded in a mod folder name
could therefore select a provider on the restarted process's startup command line.

The pure predicate accepts a NUL-free path only if it contains neither double quotes
nor `+` immediately followed by an ASCII letter or `?`. This is deliberately broader
than a list of registered option names: `a+b` and uppercase option spellings are refused,
while `c++ mod`, `a + b`, `a+1` and a trailing `+` remain accepted.

`SimpleParser.cpp:53-122` scans every `+`, including those inside values or quotes.
Each hit becomes an option only if a registered case-sensitive name plus a literal
space follows it. All names registered by `BF2Engine::parseParameters` begin with
an ASCII letter or `?`, so accepted paths cannot add options. An unquoted value ends
at whitespace, not at a quote or another `+`; a value beginning with a quote ends at
its next quote. Windows parses the raw restart line (`BF2.cpp:871-879`). Native clients
split it with `macos::splitCommandLine` and join the resulting argv with `joinArgs`.
Refusing double quotes prevents that split from exposing a hidden option name or
absorbing following arguments and changing their values. Without quotes, the splitter
only splits at space, tab, CR and LF, and the joiner never removes a separator or
inserts a letter after `+`. Its added quotes around vertical-tab/form-feed-containing
arguments do not create option starts. Thus accepted paths leave exactly the appended
options and their values intact, with a single `+modPath` read by the existing grammar.
This contract assumes the other restart arguments are valid; it does not validate
the independently supplied join address or profile nickname.

The stronger requirement that `+modPath` round-trip to the entire path is intentionally
not imposed. Mod names with plain spaces behave as in retail: the restarted client
reads the path up to its first space. Such suffixes cannot become another option or
the following option's value under this predicate. Names containing an option-shaped
piece behave as in retail when unguarded: that piece is parsed as an option. The guard
refuses that restart. No quoting or trimming is added to the production command line.

Both activation paths check before changing the command line, preparing credentials,
launching a process or setting the quit flag. A menu request posts a type-1 message
explaining that the mod path contains command-line syntax, and logs to stderr. A
mod-mismatch join sets message id 30 (unusable mod), logs to stderr and takes the
existing failed-join shutdown path. It checks the server's actual spelling, after
the case-insensitive installed-mod match: an inert installed `X+ONLINEPROVIDERCONFIG A`
must not admit a server's `mods/x+onlineProviderConfig a`.

There is no ABI, protocol or file-format change. `bf2_mod_restart_policy_check` links
the real parser and checks raw and native split/join restart lines, including a byte
sweep around `+`. The native split grammar in the fixture models `MacSystem.cpp:30-64`;
the check starts no engine, process or network connection.
