# Makes the ModDB ZIP: the files a user drags into the Battlefield 2 folder. No OpenBF2 program files;
# users build OpenBF2 from GitHub themselves.
#   powershell -File tools\make-moddb-zip.ps1
# Layout in the ZIP:
#   OpenAL32.dll, alsoft.ini         OpenAL Soft and its settings (HRTF)
#   mods\bf2ce-base\                 the mod
#   Play BF2CE (edit me).bat         example launcher
#   bf2ce-licenses\, README-BF2CE.txt
# No retail file is overwritten. The script deletes and rebuilds only its own "stage" folder.
# It builds nothing, downloads nothing, uploads nothing and never pushes.
param(
    [string]$Mod    = 'D:\OpenBF2\Battlefield 2 - NoMd5 - ExpandedCoopMaps\mods\bf2ce-base',
    [string]$OpenAL = 'D:\OpenBF2\META\resources\audio\openal-soft\openal-soft-1.25.2-bin',
    [string]$Out    = 'D:\OpenBF2\out\bf2cebase-builder\moddb',
    [string]$Name   = ('bf2ce-base-' + (Get-Date -Format 'yyyy-MM-dd'))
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

Write-Text (Join-Path $stage 'Play BF2CE (edit me).bat') @(
    '@echo off',
    'rem ===== Change the values after the "=" sign. Empty = not used. =====',
    'rem Path to the BF2.exe that you built:',
    'set "OPENBF2=C:\OpenBF2\out\build\x86\bin_client\BF2.exe"',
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

Write-Text (Join-Path $stage 'README-BF2CE.txt') @(
    'BF2CE base',
    '==========',
    'A small mod for Battlefield 2 1.50 and the files for HRTF (3D sound for headphones).',
    'This ZIP has no game program. You build OpenBF2 yourself from source.',
    'You need your own Battlefield 2 1.50. This project is not made or approved by EA or DICE.',
    '',
    '1. Build OpenBF2 (Windows, x86)',
    '   - Install: Visual Studio with C++ tools, CMake 3.21 or newer, Ninja, DirectX SDK (April 2005).',
    '   - Get the source: https://github.com/AndreasLauvhjell/OpenBF2CE, branch bf2cebase-export.',
    '   - Follow docs\building.md. Preset msvc-x86, target bf2_client (the game).',
    '     For your own server also build bf2_w32ded and bf2_aidll.',
    '',
    '2. Install these files',
    '   - Drag everything in this ZIP into your Battlefield 2 folder. No original file is replaced.',
    '',
    '3. Start',
    '   - Edit "Play BF2CE (edit me).bat": set the path to your BF2.exe and your choices. Then run it.',
    '   - By hand: with the Battlefield 2 folder as the working folder,',
    '       <your build>\BF2.exe +modPath mods/bf2ce-base',
    '',
    'Sound (HRTF)',
    '- In the game: Options, Audio. Select Creative X-Fi, EAX on, quality Ultra High. Restart the game.',
    '- The game loads OpenAL32.dll from the folder of BF2.exe, then from Windows, then from the working folder.',
    '  If sound settings fail, copy OpenAL32.dll and alsoft.ini next to your BF2.exe.',
    '- HRTF off: delete alsoft.ini.',
    '- OpenAL Soft license: bf2ce-licenses. Source: https://openal-soft.org',
    '',
    'Settings',
    '- Client: mods\bf2ce-base\Settings\openbf2-clientsettings.con',
    '- Server: mods\bf2ce-base\Settings\openbf2-serversettings.con',
    '- Each line is a console command. Remove "rem " in front of a line to use it.',
    '',
    'Switch features off',
    '  openbf2.fineMouse 0                 finer mouse steps',
    '  openbf2.hud.pointer.perFrame 0      smooth pointer on spawn screen and map',
    '  openbf2.effects.bloodSync 0         blood and flinch as in retail',
    '  openbf2.audio.directChannels 0      music and 2D sounds through HRTF again',
    '  game.lockFps <number>               frame limit; default 120 or your screen rate, 0 = no limit',
    '',
    'Joining normal (retail) servers',
    '- Set MOD=bf2 in the bat (standard game content). Do not change files in mods\bf2:',
    '  a server with content check kicks you. Features that need a BF2CE server are off there.',
    '- Not tested: PunkBuster servers.',
    '',
    'Known issues',
    '- A voice or radio line can loop without end with Creative X-Fi / EAX. Restart the game to stop it.',
    '- Single player and "Create local" are not tested.'
)

New-Item -ItemType Directory -Force $Out | Out-Null
$zip = Join-Path $Out "$Name.zip"
if (Test-Path -LiteralPath $zip) { $zip = Join-Path $Out ("$Name-" + (Get-Date -Format 'HHmmss') + '.zip') }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)

Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object { '{0,10}  {1}' -f $_.Length, $_.FullName.Substring($stage.Length + 1) }
'ZIP: {0} ({1:N1} MB)' -f $zip, ((Get-Item -LiteralPath $zip).Length / 1MB)
