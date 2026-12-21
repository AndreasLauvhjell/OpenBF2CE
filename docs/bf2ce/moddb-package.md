# ModDB package tool

Branch: `base/rf/tools/moddb-package`. Built on kr4uzi `f8cd6928e`.

`tools/make-moddb-zip.ps1` assembles the ZIP that a user drags into the Battlefield 2 folder: the mod folder, `OpenAL32.dll`, `alsoft.ini` for HRTF, licence files and three start bats (build, play, server). The ZIP has no OpenBF2 program files and no retail file; the user builds OpenBF2 from the source. The script builds nothing, downloads nothing and uploads nothing, and it only deletes its own `stage` folder. It does not change the game or the server.

**What you must do.** Run `powershell -File tools\make-moddb-zip.ps1`. The defaults point to this computer's folders; pass `-Mod`, `-OpenAL`, `-Out` and `-Name` to use other paths. The OpenAL Soft folder must hold `bin\Win32\soft_oal.dll`, `COPYING` and `LICENSE-pffft`.
