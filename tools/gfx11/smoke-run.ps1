# Unattended smoke run of the renderers: for each one start a server and a client that joins it, wait, take a picture
# of the screen, keep the logs and close both. Only the two processes it started are closed. UNTESTED in the game.
# Run "015-build dx12-renderer.bat" first. Usage: powershell -File tools\gfx11\smoke-run.ps1 [-Seconds 90]
param(
    [int]$Seconds = 90,
    [string[]]$Renderers = @('d3d9', 'dx11', 'dx12'),
    [string]$Build = 'D:\OpenBF2\out\dx12-renderer\build\x86',
    [string]$Game = 'D:\OpenBF2\Battlefield 2 Testing versions\OpenBF2CE',
    [string]$Out = 'D:\OpenBF2\out\dx12-renderer\logs',
    [int]$Port = 16732
)
$ErrorActionPreference = 'Stop'
$server = Join-Path $Build 'server\bin\bf2_w32ded.exe'
$client = Join-Path $Build 'client\bin_client\BF2.exe'
foreach ($file in $server, $client) { if (-not (Test-Path -LiteralPath $file)) { throw "not built: $file" } }
if (Get-Process BF2, bf2_w32ded -ErrorAction SilentlyContinue) { throw 'a BF2 client or server already runs' }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing

$settings = Join-Path $Game 'mods\lauvhjells\Settings'
$config = Get-Content -LiteralPath (Join-Path $settings 'ServerSettings.con')
$config += "sv.serverName `"OpenBF2 smoke`"", "sv.serverPort $Port", 'sv.internet 0', 'sv.punkBuster 0',
    'sv.numPlayersNeededToStart 1', 'sv.coopBotCount 32'
Set-Content -LiteralPath (Join-Path $settings 'smoke-serversettings.con') -Value $config -Encoding Ascii
Set-Content -LiteralPath (Join-Path $settings 'smoke-maplist.con') -Value 'mapList.append dragon_valley gpm_coop 64' -Encoding Ascii

$stamp = Get-Date -Format yyyyMMdd-HHmmss
foreach ($renderer in $Renderers) {
    $run = Join-Path $Out "smoke-$stamp-$renderer"
    New-Item -ItemType Directory -Force $run | Out-Null
    $env:BF2_GFX_DX11 = [string][int]($renderer -eq 'dx11')
    $env:BF2_GFX_DX12 = [string][int]($renderer -eq 'dx12')
    $s = $null; $c = $null
    try {
        $s = Start-Process -FilePath $server -WorkingDirectory $Game -PassThru -RedirectStandardError "$run\server.log" `
            -ArgumentList "+modPath mods/lauvhjells +ai 1 +config mods/lauvhjells/Settings/smoke-serversettings.con +mapList mods/lauvhjells/Settings/smoke-maplist.con +port $Port"
        for ($i = 0; $i -lt 180 -and -not (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }
        $c = Start-Process -FilePath $client -WorkingDirectory $Game -PassThru -RedirectStandardError "$run\client.log" `
            -ArgumentList "+modPath mods/lauvhjells +fullscreen 0 +szx 1600 +szy 900 +multi 1 +joinServer 127.0.0.1 +port $Port +restart"
        Start-Sleep $Seconds
        $area = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $picture = New-Object System.Drawing.Bitmap $area.Width, $area.Height
        $graphics = [System.Drawing.Graphics]::FromImage($picture)
        $graphics.CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
        $picture.Save("$run\screen.png")
        $graphics.Dispose(); $picture.Dispose()
        "$renderer client alive: $(-not $c.HasExited)" | Tee-Object "$run\summary.txt"
    }
    finally {
        foreach ($p in $c, $s) { if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
        $log = Join-Path $Game 'RendDX9Rebuilt.log'
        if (Test-Path -LiteralPath $log) { Copy-Item -LiteralPath $log $run -Force }
    }
}
