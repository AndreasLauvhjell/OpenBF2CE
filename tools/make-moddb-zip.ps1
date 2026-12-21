# Makes the ModDB ZIP: the files a user drags into the Battlefield 2 folder. No OpenBF2 program files;
# users build OpenBF2 from GitHub themselves.
#   powershell -File tools\make-moddb-zip.ps1
# Layout in the ZIP:
#   OpenAL32.dll, alsoft.ini         OpenAL Soft and its settings (HRTF)
#   mods\bf2ce-base\                 the mod
#   2 Play / 3 Server .bat           optional: start client, start server (x64 programs from the GitHub release)
#   1 Build .bat                      only with -IncludeBuildBat (obsolete since the GitHub release)
#   bf2ce-licenses\, README-BF2CE.txt
# No retail file is overwritten. The script deletes and rebuilds only its own "stage" folder.
# It builds nothing, downloads nothing, uploads nothing and never pushes.
param(
    [string]$Mod    = 'D:\OpenBF2\Battlefield 2 - NoMd5 - ExpandedCoopMaps\mods\bf2ce-base',
    [string]$OpenAL = 'D:\OpenBF2\META\resources\audio\openal-soft\openal-soft-1.25.2-bin',
    [string]$Out    = 'D:\OpenBF2\out\bf2cebase-builder\moddb',
    [string]$Name   = ('bf2ce-base-' + (Get-Date -Format 'yyyy-MM-dd')),
    # The build bat is obsolete (the programs come from the GitHub release). Off by default.
    [switch]$IncludeBuildBat,
    # The play and server bats are optional extras. Off by default.
    [switch]$IncludeBats
)
$ErrorActionPreference = 'Stop'
foreach ($p in @("$Mod\Mod.desc", "$OpenAL\bin\Win32\soft_oal.dll", "$OpenAL\COPYING")) {
    if (-not (Test-Path -LiteralPath $p)) { throw "Missing: $p" }
}

$stage = Join-Path $Out 'stage'
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
$dstMod = Join-Path $stage 'mods\bf2ce-base'
$lic = Join-Path $stage 'bf2ce-licenses'
New-Item -ItemType Directory -Force $dstMod, $lic | Out-Null

# Mod folder without logs and caches.
Get-ChildItem -LiteralPath $Mod -Recurse -File |
    Where-Object { $_.FullName -notmatch '\\(Logs|cache|__pycache__)\\' -and $_.Extension -notin '.log', '.pyc', '.bak', '.orig' } |
    ForEach-Object {
        $to = Join-Path $dstMod $_.FullName.Substring($Mod.Length).TrimStart('\')
        New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $to
    }

# Only OpenAL32.dll: a retail game folder has no file of that name (BF2OpenAL.dll stays untouched).
Copy-Item "$OpenAL\bin\Win32\soft_oal.dll" (Join-Path $stage 'OpenAL32.dll')
Copy-Item "$OpenAL\COPYING" "$lic\OpenAL-Soft-COPYING.txt"
Copy-Item "$OpenAL\LICENSE-pffft" "$lic\OpenAL-Soft-LICENSE-pffft.txt"

function Write-Text($path, $lines) { [IO.File]::WriteAllText($path, (($lines -join "`r`n") + "`r`n"), [Text.Encoding]::ASCII) }

Write-Text (Join-Path $stage 'alsoft.ini') @(
    '# OpenAL Soft settings for BF2CE. This file makes HRTF (3D sound for headphones) active.',
    '# Speakers instead of headphones: delete this file.',
    '[general]',
    'channels = stereo',
    'stereo-mode = headphones',
    'stereo-encoding = hrtf'
)

if ($IncludeBuildBat) {
Write-Text (Join-Path $stage '1 Build BF2CE (edit me).bat') @(
    '@echo off',
    'rem Builds the OpenBF2 client and server (x86) from the source code. Downloads nothing.',
    'rem ===== Change the values after the "=" sign. =====',
    'rem Folder with the source code (git clone, branch bf2cebase):',
    'set "SRC=C:\OpenBF2"',
    'rem Where the finished programs go. The play and server bats look here:',
    'set "OUT=%~dp0openbf2"',
    'rem ===== No changes needed below this line. =====',
    'setlocal',
    'set "GAME=%~dp0."',
    'if not exist "%SRC%\CMakeLists.txt" goto nosource',
    'if not exist "%GAME%\mods\bf2ce-base\Mod.desc" goto nogame',
    'call "%SRC%\Code\Build\vsdevcmd.cmd" -arch=x86',
    'if errorlevel 1 goto novs',
    'where cl >nul 2>nul || goto novs',
    'where cmake >nul 2>nul || goto nocmake',
    'where ninja >nul 2>nul || goto noninja',
    'cd /d "%SRC%" || goto nosource',
    'set "PY=%SRC%\Code\BF2\External\python-embedded\OBJ\python\release"',
    'if not exist "%PY%\dice_py.lib" call "%SRC%\Code\Build\python\build_python.cmd" x86',
    'if not exist "%PY%\dice_py.lib" goto failed',
    'set "B=%SRC%\out\build\bf2ce-x86"',
    'if not exist "%B%\CMakeCache.txt" cmake --preset msvc-x86 -B "%B%" -DBF2_GAME_DIR="%GAME:\=/%" -DBF2_DICE_PY_DLL="%PY:\=/%/dice_py.dll" -DBF2_DICE_PY_LIB="%PY:\=/%/dice_py.lib"',
    'if errorlevel 1 goto failed',
    'cmake --build "%B%" --target bf2_client bf2_w32ded bf2_aidll',
    'if errorlevel 1 goto failed',
    'if not exist "%OUT%\client" mkdir "%OUT%\client"',
    'if not exist "%OUT%\server" mkdir "%OUT%\server"',
    'copy /y "%B%\bin_client\*.exe" "%OUT%\client\" >nul || goto nocopy',
    'copy /y "%B%\bin_client\*.dll" "%OUT%\client\" >nul || goto nocopy',
    'copy /y "%B%\bin\*.exe" "%OUT%\server\" >nul || goto nocopy',
    'copy /y "%B%\bin\*.dll" "%OUT%\server\" >nul || goto nocopy',
    'if exist "%GAME%\OpenAL32.dll" copy /y "%GAME%\OpenAL32.dll" "%OUT%\client\" >nul',
    'if exist "%GAME%\alsoft.ini" copy /y "%GAME%\alsoft.ini" "%OUT%\client\" >nul',
    'rem 4 GB flag (Large Address Aware) on the built 32-bit programs.',
    'for %%F in ("%OUT%\client\BF2.exe" "%OUT%\server\bf2_w32ded.exe") do (',
    '    set "LAA=%%~fF"',
    '    powershell -NoProfile -Command "$p=$env:LAA; $b=[IO.File]::ReadAllBytes($p); $o=[BitConverter]::ToInt32($b,60)+22; $b[$o]=$b[$o] -bor 32; [IO.File]::WriteAllBytes($p,$b)"',
    ')',
    'echo.',
    'echo DONE.',
    'echo Client: %OUT%\client\BF2.exe',
    'echo Server: %OUT%\server\bf2_w32ded.exe',
    'pause',
    'exit /b 0',
    ':nosource',
    'echo ERROR: no source code in "%SRC%". Edit the SRC line in this file.',
    'goto stop',
    ':nogame',
    'echo ERROR: keep this .bat in your Battlefield 2 folder, together with the mods\bf2ce-base folder.',
    'goto stop',
    ':novs',
    'echo ERROR: the Visual Studio C++ tools were not found. Install "Desktop development with C++".',
    'goto stop',
    ':nocmake',
    'echo ERROR: CMake was not found. Install CMake 3.21 or newer and put it on PATH.',
    'goto stop',
    ':noninja',
    'echo ERROR: Ninja was not found. Install Ninja and put it on PATH.',
    'goto stop',
    ':failed',
    'echo ERROR: the build failed. Read the messages above. The client needs the DirectX SDK (April 2005),',
    'echo see docs\building.md in the source folder.',
    'goto stop',
    ':nocopy',
    'echo ERROR: copying the programs to "%OUT%" failed. Close the game and the server, then run again.',
    ':stop',
    'pause',
    'exit /b 1'
)
}

if ($IncludeBats) {
Write-Text (Join-Path $stage '2 Play BF2CE (edit me).bat') @(
    '@echo off',
    'rem ===== Change the values after the "=" sign. Empty = not used. =====',
    'rem Path to BF2.exe from the GitHub release (openbf2\client):',
    'set "OPENBF2=%~dp0openbf2\client\BF2.exe"',
    'rem Mod to start: bf2ce-base, or bf2 to join normal (retail) servers:',
    'set "MOD=bf2ce-base"',
    'rem 1 = window, 0 = full screen (full screen uses the resolution from the game options):',
    'set "WINDOWED=1"',
    'set "WIDTH=1600"',
    'set "HEIGHT=900"',
    'rem 1 = skip the intro movies:',
    'set "SKIPINTRO=1"',
    'rem Join a server at start:',
    'set "SERVER="',
    'set "PORT="',
    'set "PASSWORD="',
    'rem Player name and password of your online account:',
    'set "PLAYERNAME="',
    'set "PLAYERPASSWORD="',
    'rem Anything else, for example: +noSound 1   +multi 1   +wx 0 +wy 0   +lowPriority 1',
    'set "EXTRA="',
    'rem ===== No changes needed below this line. =====',
    'set "ALSOFT_CONF=%~dp0alsoft.ini"',
    'cd /d "%~dp0"',
    'if not exist "%OPENBF2%" (echo Edit this file: BF2.exe not found at "%OPENBF2%" & pause & exit /b 1)',
    'set "ARGS=+modPath mods/%MOD%"',
    'if "%WINDOWED%"=="1" set "ARGS=%ARGS% +fullscreen 0 +szx %WIDTH% +szy %HEIGHT%"',
    'if "%SKIPINTRO%"=="1" set "ARGS=%ARGS% +restart"',
    'if not "%SERVER%"=="" set "ARGS=%ARGS% +joinServer %SERVER%"',
    'if not "%PORT%"=="" set "ARGS=%ARGS% +port %PORT%"',
    'if not "%PASSWORD%"=="" set "ARGS=%ARGS% +password "%PASSWORD%""',
    'if not "%PLAYERNAME%"=="" set "ARGS=%ARGS% +playerName "%PLAYERNAME%""',
    'if not "%PLAYERPASSWORD%"=="" set "ARGS=%ARGS% +playerPassword "%PLAYERPASSWORD%""',
    '"%OPENBF2%" %ARGS% %EXTRA% %*'
)

Write-Text (Join-Path $stage '3 Server BF2CE (edit me).bat') @(
    '@echo off',
    'rem Starts the OpenBF2 dedicated server.',
    'rem ===== Change the values after the "=" sign. Empty = not used. =====',
    'rem Path to bf2_w64ded.exe from the GitHub release (openbf2\server):',
    'set "OPENBF2=%~dp0openbf2\server\bf2_w64ded.exe"',
    'set "MOD=bf2ce-base"',
    'rem Network port (UDP):',
    'set "PORT=16568"',
    'rem Map list file, inside the Battlefield 2 folder:',
    'set "MAPLIST=mods/bf2ce-base/Settings/maplist.con"',
    'rem Maximum number of players:',
    'set "PLAYERS="',
    'rem Server name, bots and other server options: mods\bf2ce-base\Settings\ServerSettings.con',
    'rem Tick rate: mods\bf2ce-base\Settings\openbf2-serversettings.con (120 by default).',
    'rem With a tick rate above 30, unmodified retail clients can not join.',
    'rem Anything else, for example: +gameMode gpm_coop',
    'set "EXTRA="',
    'rem ===== No changes needed below this line. =====',
    'cd /d "%~dp0"',
    'if not exist "%OPENBF2%" (echo Edit this file: server not found at "%OPENBF2%" & pause & exit /b 1)',
    'set "ARGS=+modPath mods/%MOD% +config mods/%MOD%/Settings/ServerSettings.con"',
    'if not "%MAPLIST%"=="" set "ARGS=%ARGS% +mapList %MAPLIST%"',
    'if not "%PORT%"=="" set "ARGS=%ARGS% +port %PORT%"',
    'if not "%PLAYERS%"=="" set "ARGS=%ARGS% +maxPlayers %PLAYERS%"',
    '"%OPENBF2%" %ARGS% %EXTRA% %*',
    'pause'
)
}

Write-Text (Join-Path $stage 'README-BF2CE.txt') @(
    'BF2CE base',
    '==========',
    'The BF2CE base mod for Battlefield 2 1.50 and the HRTF settings (3D sound for headphones).',
    'This ZIP has no game program. The programs come from the GitHub release (see step 2).',
    'You need your own Battlefield 2 1.50. This project is not made or approved by EA or DICE.',
    '',
    'Use BF2CE in another mod',
    '- Start the programs with +modPath mods/<your mod>. They work with any mod folder.',
    '- Optional: copy these two loose files from mods\\bf2ce-base\\Settings (they have a comment above every setting)',
    '  into mods\\<your mod>\\Settings:',
    '    openbf2-clientsettings.con   the client reads it at start and after each level load',
    '    openbf2-serversettings.con   the server reads it at start (tick rate, network profile, hit registration, bots)',
    '  Without them the defaults apply: the server runs at 30 Hz with the retail network profile. On the client the',
    '  OpenBF2 features are on (multithreading, finer mouse steps, HUD pointer, blood sync). Raw mouse is off:',
    '  start the client with +rawMouse 1 to turn it on.',
    '- Tick rate above 30 Hz: set openbf2.sv.tickRate in the server file and keep openbf2.sv.netProfile openbf2.',
    '  Only OpenBF2 clients of the same build can join. Retail clients need 30 Hz.',
    '- HRTF (3D sound) is not part of a mod: alsoft.ini in the Battlefield 2 folder, BF2OpenAL.dll in openbf2\\client',
    '  (it comes with the release).',
    '- Nothing else in the mod is needed for these features. The rest is normal Battlefield 2 mod content.',
    '  Not checked: that the HUD and font changes of bf2ce-base need nothing from its mod folder.',
    '- Do not change anything in mods\\bf2 if you want to join normal servers.',
    '',
    '1. Install the mod',
    '   - Drag everything in this ZIP into your Battlefield 2 folder. No original file is replaced.',
    '   - You get the folder mods\bf2ce-base and alsoft.ini. It also has OpenAL32.dll (32-bit, see Sound).',
    '',
    '2. Install the programs (GitHub release)',
    '   - Download bf2cebase-<version>-windows-x64-programs.zip from',
    '     https://github.com/AndreasLauvhjell/OpenBF2CE/releases',
    '   - Unpack it into the same Battlefield 2 folder. It makes openbf2\client and openbf2\server',
    '     (BF2.exe, bf2_w64ded.exe, plugin DLLs, BF2OpenAL.dll). Nothing is built on your PC.',
    '   - The client needs the 64-bit d3dx9_25.dll (DirectX 9, April 2005). Put it in openbf2\client.',
    '',
    '3. Play',
    '   - Start openbf2\client\BF2.exe with the Battlefield 2 folder as working folder:',
    '       BF2.exe +modPath mods/bf2ce-base +fullscreen 0 +szx 1600 +szy 900',
    '   - Make a shortcut to BF2.exe with these options if you like.',
    '',
    '4. Host a server',
    '   - Start openbf2\server\bf2_w64ded.exe with:',
    '       +modPath mods/bf2ce-base +config mods/bf2ce-base/Settings/ServerSettings.con',
    '       +mapList mods/bf2ce-base/Settings/maplist.con +port 16568',
    '   - Join your own server: client option +joinServer 127.0.0.1 +port 16568 +multi 1.',
    '   - Tick rate and network profile: mods\bf2ce-base\Settings\openbf2-serversettings.con (120 Hz by default).',
    '     Above 30 Hz only OpenBF2 clients of the same build can join. Retail clients need 30.',
    '',
    'Sound (HRTF)',
    '- In the game: Options, Audio. Select Creative X-Fi, EAX on, quality Ultra High. Restart the game.',
    '- The 64-bit release has OpenAL Soft as BF2OpenAL.dll in openbf2\client. alsoft.ini (this ZIP) holds the HRTF settings.',
    '  Start the client with the environment variable ALSOFT_CONF set to the full path of alsoft.ini if HRTF stays off.',
    '- OpenAL32.dll in this ZIP is a 32-bit file. The 64-bit client does not use it (unverified); delete it if the client',
    '  fails to start.',
    '- HRTF off: delete alsoft.ini.',
    '- OpenAL Soft license: bf2ce-licenses. Source: https://openal-soft.org',
    '',
    'Settings',
    '- Client: mods\bf2ce-base\Settings\openbf2-clientsettings.con',
    '- Server: mods\bf2ce-base\Settings\openbf2-serversettings.con',
    '- Each line is a console command. Remove "rem " in front of a line to use it. Every setting has a comment line.',
    '- Multithreading is on by default on the client. Turn it off: openbf2.mt.render 0, openbf2.mt.packet 0, openbf2.mt.workers 0.',
    '',
    'Switch features off',
    '  openbf2.fineMouse 0                 finer mouse steps',
    '  openbf2.hud.pointer.perFrame 0      smooth pointer on spawn screen and map',
    '  openbf2.effects.bloodSync 0         blood and flinch as in retail',
    '  openbf2.audio.directChannels 0      music and 2D sounds through HRTF again',
    '  game.lockFps <number>               frame limit; default 120 or your screen rate, 0 = no limit',
    '',
    'Joining normal (retail) servers',
    '- Start the client with +modPath mods/bf2 (standard game content). Do not change files in mods\bf2:',
    '  a server with content check kicks you. Features that need a BF2CE server are off there.',
    '- Not tested: PunkBuster servers.',
    '',
    'Known issues',
    '- A voice or radio line can loop without end with Creative X-Fi / EAX. Restart the game to stop it.',
    '- Single player and "Create local" are not tested.',
    '- Nothing is built on your PC: the programs come from the release.'
)

New-Item -ItemType Directory -Force $Out | Out-Null
$zip = Join-Path $Out "$Name.zip"
if (Test-Path -LiteralPath $zip) { $zip = Join-Path $Out ("$Name-" + (Get-Date -Format 'HHmmss') + '.zip') }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)

Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object { '{0,10}  {1}' -f $_.Length, $_.FullName.Substring($stage.Length + 1) }
'ZIP: {0} ({1:N1} MB)' -f $zip, ((Get-Item -LiteralPath $zip).Length / 1MB)
