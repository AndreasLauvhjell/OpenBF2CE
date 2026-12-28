# Chooses the shader tier of the bf2ce-enhanced mod by rewriting ONE line of its ClientArchives.con (the mount of the tier zip).
# Usage: select-tier.ps1 -Tier 2005|2026|2026s6|2026f [... 2026 = realistic, 2026s6 = realistic with shader model 6, 2026f = faithful; 2010, 2015 and 2020 are on hold] -Game <game folder>
# Only one tier zip is ever mounted. Run pack-enhanced-shaders.ps1 first. After changing the tier, restart the game (archives are mounted at start).
param([Parameter(Mandatory=$true)][ValidateSet("2005","2010","2015","2020","2026","2026s6","2026f")][string]$Tier,
      [Parameter(Mandatory=$true)][string]$Game)
$names = @{ "2005" = "2005_vanilla"; "2010" = "2010_vanillaplus"; "2015" = "2015_vanillaplusplus"; "2020" = "2020_modern"; "2026" = "2026_realistic_sm5"; "2026s6" = "2026_realistic_sm6"; "2026f" = "2026_faithful" }
$con = Join-Path $Game "mods\$(if ($env:ENHANCED_MOD) { $env:ENHANCED_MOD } else { 'bf2ce-enhanced' })\ClientArchives.con"
$lines = Get-Content $con
$out = foreach ($l in $lines) {
  if ($l -match '^fileManager\.mountArchive\s+openbf2_(shaders_\S+|enhanced_shaders)_client\.zip\s+Shaders') {
    "fileManager.mountArchive openbf2_shaders_$($names[$Tier])_client.zip Shaders"
  } else { $l }
}
$zip = Join-Path (Split-Path $con) "openbf2_shaders_$($names[$Tier])_client.zip"
if (-not (Test-Path $zip)) { Write-Host "STOP: $zip is missing, nothing changed. Run pack-enhanced-shaders.ps1 first."; exit 1 }
Set-Content -Path $con -Value $out -Encoding ASCII
Write-Host "tier $Tier selected: openbf2_shaders_$($names[$Tier])_client.zip"
