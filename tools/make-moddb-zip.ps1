# Makes the ModDB ZIP of bf2ce-base: rebuilt binaries, the mod folder, OpenAL Soft for HRTF and a README.
#   powershell -File tools\make-moddb-zip.ps1
# Layout in the ZIP:
#   Battlefield 2\bf2ce\client\      rebuilt client, OpenAL Soft, alsoft.ini
#   Battlefield 2\bf2ce\server\      rebuilt dedicated server
#   Battlefield 2\mods\bf2ce-base\   the mod
#   Battlefield 2\*.bat, README
# No retail file is overwritten. The script deletes and rebuilds only its own "stage" folder.
# It never uploads and never pushes.
param(
    [string]$Build  = 'D:\OpenBF2\out\bf2cebase-builder\export\x86',   # export build: no test logging
    [string]$Mod    = 'D:\OpenBF2\Battlefield 2 - NoMd5 - ExpandedCoopMaps\mods\bf2ce-base',
    [string]$OpenAL = 'D:\OpenBF2\META\resources\audio\openal-soft\openal-soft-1.25.2-bin',
    [string]$Out    = 'D:\OpenBF2\out\bf2cebase-builder\moddb',
    [string]$Name   = ('bf2ce-base-' + (Get-Date -Format 'yyyy-MM-dd'))
)
$ErrorActionPreference = 'Stop'

$client = Join-Path $Build 'client\bin_client'
$server = Join-Path $Build 'server\bin'
foreach ($p in @("$client\BF2.exe", "$server\bf2_w32ded.exe", "$Mod\Mod.desc", "$OpenAL\bin\Win32\soft_oal.dll", "$OpenAL\COPYING")) {
    if (-not (Test-Path -LiteralPath $p)) { throw "Missing: $p" }
}

$stage = Join-Path $Out 'stage'
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
$game = Join-Path $stage 'Battlefield 2'
$dstClient = Join-Path $game 'bf2ce\client'
$dstServer = Join-Path $game 'bf2ce\server'
$dstMod = Join-Path $game 'mods\bf2ce-base'
New-Item -ItemType Directory -Force $dstClient, $dstServer, $dstMod | Out-Null

# Binaries only: no .pdb, .map, no test copies.
Get-ChildItem -LiteralPath $client -File | Where-Object { $_.Extension -in '.exe', '.dll' } | Copy-Item -Destination $dstClient
Get-ChildItem -LiteralPath $server -File | Where-Object { $_.Extension -in '.exe', '.dll' } | Copy-Item -Destination $dstServer
# AIDLL_w32ded.dll is built next to the server on some configurations only.
if (-not (Test-Path -LiteralPath "$dstServer\AIDLL_w32ded.dll")) { Write-Warning 'No AIDLL_w32ded.dll in the server build: the server uses the one in the game folder.' }

# 4 GB flag (Large Address Aware) on the 32-bit programs, as retail has on its client.
foreach ($exe in "$dstClient\BF2.exe", "$dstServer\bf2_w32ded.exe") {
    $b = [IO.File]::ReadAllBytes($exe)
    $o = [BitConverter]::ToInt32($b, 0x3C) + 22
    $b[$o] = $b[$o] -bor 0x20
    [IO.File]::WriteAllBytes($exe, $b)
}

# Mod folder without logs and caches.
Get-ChildItem -LiteralPath $Mod -Recurse -File |
    Where-Object { $_.FullName -notmatch '\\(Logs|cache|__pycache__)\\' -and $_.Extension -notin '.log', '.pyc', '.bak', '.orig' } |
    ForEach-Object {
        $rel = $_.FullName.Substring($Mod.Length).TrimStart('\')
        $to = Join-Path $dstMod $rel
        New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $to
    }

# OpenAL Soft under both names. The program folder is searched first, so the retail DLL stays as it is.
Copy-Item "$OpenAL\bin\Win32\soft_oal.dll" "$dstClient\BF2OpenAL.dll"
Copy-Item "$OpenAL\bin\Win32\soft_oal.dll" "$dstClient\OpenAL32.dll"
$lic = Join-Path $game 'bf2ce\licenses'
New-Item -ItemType Directory -Force $lic | Out-Null
Copy-Item "$OpenAL\COPYING" "$lic\OpenAL-Soft-COPYING.txt"
Copy-Item "$OpenAL\LICENSE-pffft" "$lic\OpenAL-Soft-LICENSE-pffft.txt"
$repoLicense = Join-Path $PSScriptRoot '..\LICENSE'
if (Test-Path -LiteralPath $repoLicense) { Copy-Item -LiteralPath $repoLicense "$lic\OpenBF2-LICENSE.txt" }

function Write-Text($path, $lines) { [IO.File]::WriteAllText($path, (($lines -join "`r`n") + "`r`n"), [Text.Encoding]::ASCII) }

Write-Text "$dstClient\alsoft.ini" @(
    '# OpenAL Soft settings for BF2CE. This file makes HRTF (3D sound for headphones) active.',
    '# Speakers instead of headphones: delete this file.',
    '[general]',
    'channels = stereo',
    'stereo-mode = headphones',
    'stereo-encoding = hrtf'
)

Write-Text "$game\Play BF2CE.bat" @(
    '@echo off',
    'rem Starts the rebuilt client with the BF2CE mod. The game folder is the working folder.',
    'cd /d "%~dp0"',
    '"%~dp0bf2ce\client\BF2.exe" +modPath mods/bf2ce-base %*'
)
Write-Text "$game\Play BF2CE client - standard BF2 mod.bat" @(
    '@echo off',
    'rem Starts the rebuilt client with the standard mods/bf2 content, to join servers that run it.',
    'cd /d "%~dp0"',
    '"%~dp0bf2ce\client\BF2.exe" %*'
)
Write-Text "$game\Start BF2CE server.bat" @(
    '@echo off',
    'rem Starts the rebuilt dedicated server with the settings in mods\bf2ce-base\Settings.',
    'cd /d "%~dp0"',
    '"%~dp0bf2ce\server\bf2_w32ded.exe" +modPath mods/bf2ce-base +config mods/bf2ce-base/Settings/ServerSettings.con +mapList mods/bf2ce-base/Settings/maplist.con',
    'pause'
)

Write-Text "$game\README-BF2CE.txt" @(
    'BF2CE base',
    '==========',
    'A rebuilt Battlefield 2 client and server with a small mod. You need your own Battlefield 2 1.50.',
    'This is a test release. It is not made or approved by EA or DICE.',
    '',
    'Install',
    '1. Unzip into the folder that CONTAINS your "Battlefield 2" folder. The files merge into it.',
    '2. No original file is replaced.',
    '3. You need the Microsoft Visual C++ Redistributable 2015-2022, x86 (32-bit).',
    '',
    'Start',
    '- "Play BF2CE.bat": the client with the BF2CE mod.',
    '- "Play BF2CE client - standard BF2 mod.bat": the rebuilt client with the normal BF2 content.',
    '- "Start BF2CE server.bat": a server with the BF2CE mod (map list: mods\bf2ce-base\Settings\maplist.con).',
    '- Your normal BF2.exe works as before.',
    '',
    'Sound (HRTF)',
    '- In the game: Options, Audio. Select Creative X-Fi, EAX on, quality Ultra High. Restart the game.',
    '- HRTF off: delete bf2ce\client\alsoft.ini.',
    '- OpenAL Soft is in bf2ce\client. License: bf2ce\licenses. Source: https://openal-soft.org',
    '',
    'Settings',
    '- Client: mods\bf2ce-base\Settings\openbf2-clientsettings.con',
    '- Server: mods\bf2ce-base\Settings\openbf2-serversettings.con',
    '- Each line is a console command. Remove "rem " in front of a line to use it.',
    '- With the standard BF2 mod, the client reads mods\bf2\settings\openbf2-clientsettings.con.',
    '',
    'Switch features off (value 0)',
    '  openbf2.fineMouse 0                 finer mouse steps',
    '  openbf2.hud.pointer.perFrame 0      smooth pointer on spawn screen and map',
    '  openbf2.effects.bloodSync 0         blood and flinch as in retail',
    '  openbf2.audio.directChannels 0      music and 2D sounds through HRTF again',
    '  game.lockFps <number>               frame limit; the default is 120 or your screen rate, 0 = no limit',
    '',
    'Joining normal (retail) servers',
    '- Use the "standard BF2 mod" bat. Do not change files in mods\bf2: a server with content check kicks you.',
    '- The added features that need a BF2CE server are off there.',
    '- Not tested: PunkBuster servers.',
    '',
    'Known issues',
    '- A voice or radio line can loop without end with Creative X-Fi / EAX. Restart the game to stop it.',
    '- The 32-bit build is not optimised yet, so the frame rate can be lower than retail.',
    '- Single player and "Create local" with this client are not tested.'
)

$zip = Join-Path $Out "$Name.zip"
if (Test-Path -LiteralPath $zip) { $zip = Join-Path $Out ("$Name-" + (Get-Date -Format 'HHmmss') + '.zip') }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)

Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object { '{0,10}  {1}' -f $_.Length, $_.FullName.Substring($stage.Length + 1) }
'ZIP: {0} ({1:N1} MB)' -f $zip, ((Get-Item -LiteralPath $zip).Length / 1MB)
