# Raw Input mouse backend

Branch: `rf/feature/raw-mouse-input`. Built on kr4uzi `f8cd6928e`.

Retail reads the mouse through a 128-event DirectInput buffer. When a poll overflows, the whole poll is discarded, so fast movement on a high-polling mouse can be lost. With the start option `+rawMouse 1` the client reads the mouse through `WM_INPUT` (Windows Raw Input) instead. Without the option the DirectInput path is unchanged. It is client only: nothing is sent to the server and no file format changes.

**What you must do.** Add `+rawMouse 1` to the command line of the client, for example `BF2.exe +modPath mods/<mod> +rawMouse 1`. Remove it to go back to the retail path. Windows only.
