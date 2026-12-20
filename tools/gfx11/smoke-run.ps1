# Unattended smoke run in the order pure D3DX9_43, DX11, DX12. It drives the existing start bats, so server, client,
# shader cache parking and restore are the same as in a manual run. For each renderer it waits until the client has
# run for -Seconds, takes a picture of the primary screen, closes the client (the bat then cleans up) and the server.
# It closes only BF2 processes that run from the out folder of that bat. Build first: 013-build and 015-build.
# Only with a free test window: nothing else of BF2 may run.
# Usage: powershell -ExecutionPolicy Bypass -File tools\gfx11\smoke-run.ps1 [-Seconds 90] [-Only dx12]
param(
    [int]$Seconds = 90,
    [string[]]$Only = @('d3d9', 'dx11', 'dx12'),
    [string]$Root = 'D:\OpenBF2',
    [string]$Out = 'D:\OpenBF2\out\dx12-renderer\logs'
)
$ErrorActionPreference = 'Stop'
$runs = @{
    d3d9 = @{ Bat = "$Root\013-start dx9-pure-43.bat";  Variant = '3'; Build = "$Root\out\dx9-pure-43\build" }
    dx11 = @{ Bat = "$Root\015-start dx12-renderer.bat"; Variant = '2'; Build = "$Root\out\dx12-renderer\build" }
    dx12 = @{ Bat = "$Root\015-start dx12-renderer.bat"; Variant = '3'; Build = "$Root\out\dx12-renderer\build" }
}
if (Get-Process BF2, bf2_w32ded, BF2Editor -ErrorAction SilentlyContinue) { throw 'BF2 or the editor already runs' }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$shots = Join-Path $Out ('smoke-' + (Get-Date -Format yyyyMMdd-HHmmss))
New-Item -ItemType Directory -Force $shots | Out-Null

function Get-Own($name, $build) { Get-Process $name -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$build\*" } }

foreach ($renderer in $Only) {
    $run = $runs[$renderer]
    $bat = $null
    $result = 'client did not start'
    try {
        # stdin is empty, so a stale-build question of the bat answers itself with "no" and pause returns
        $bat = Start-Process cmd.exe -ArgumentList "/c `"`"$($run.Bat)`" $($run.Variant) < nul > `"$shots\$renderer-bat.log`" 2>&1`"" -PassThru
        for ($i = 0; $i -lt 300 -and -not $bat.HasExited -and -not (Get-Own BF2 $run.Build); $i++) { Start-Sleep 1 }
        if (Get-Own BF2 $run.Build) {
            for ($i = 0; $i -lt $Seconds -and (Get-Own BF2 $run.Build); $i++) { Start-Sleep 1 }
            $result = if (Get-Own BF2 $run.Build) { "client ran $Seconds s" } else { "client ended after $i s" }
            $area = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
            $picture = New-Object System.Drawing.Bitmap $area.Width, $area.Height
            $graphics = [System.Drawing.Graphics]::FromImage($picture)
            $graphics.CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
            $picture.Save("$shots\$renderer.png")
            $graphics.Dispose(); $picture.Dispose()
        }
    }
    finally {
        Get-Own BF2 $run.Build | Stop-Process -Force
        if ($bat) { $bat.WaitForExit(60000) | Out-Null }
        Get-Own bf2_w32ded $run.Build | Stop-Process -Force
        "$renderer $result" | Tee-Object -FilePath "$shots\summary.txt" -Append
        Start-Sleep 5
    }
}
"pictures and summary: $shots"
