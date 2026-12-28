# Packs the enhanced shader sources into FOUR zips for the bf2ce-enhanced mod (2005, 2026 realistic for shader model 5 and for shader model 6, 2026 faithful). -OnHold also packs 2010, 2015 and 2020, which are not worked on now.
#   2005 vanilla      openbf2_shaders_2005_vanilla_client.zip        what DX12 does now (no override files; only the tier include)
#   2010 vanilla+     openbf2_shaders_2010_vanillaplus_client.zip    a bit better everywhere, close to vanilla colour and brightness
#   2015 vanillaplusplus  openbf2_shaders_2015_vanillaplusplus_client.zip   more of everything plus new things
#   2020 modern       openbf2_shaders_2020_modern_client.zip         all modern effects that still fit a stable 165 fps at 4K (RX 7900 XTX goal, GUESS until measured)
#   2026 realistic    openbf2_shaders_2026_realistic_sm5_client.zip  the main version, no fps limit: light behaves as in nature, free to differ from the stock picture
#   2026 realistic    openbf2_shaders_2026_realistic_sm6_client.zip  the same for shader model 6 (DX12 only, needs dxcompiler.dll and dxil.dll beside the game). Without them, or on an older card, it draws as sm5
#   2026 faithful     openbf2_shaders_2026_faithful_client.zip       the same effects, on average as bright as the stock picture
# ONE shared source folder (this one). Each zip holds the files whose manifest minimum tier is <= its tier, plus a generated OpenBF2_Tier.fxh
# (#define OBF2_TIER <year>, then the shared strength table OpenBF2_Strength.fxh) that the shared sources include. That file also tells the renderer what the zip holds: a stamp over the content of all files
# (part of the folder name of the compiled effects, so an old compiled file is never used for a changed zip) and one line per override (for the SUMMARY line in the log). Only ONE of the zips may be mounted at a time (they all mount as "Shaders").
# Files at the zip root, like mods/bf2/Shaders_client.zip. No file outside the mod folder is written.
# Usage: pack-enhanced-shaders.ps1 -Game <game folder>    into the mod folder mods\bf2ce-enhanced of that game
#        pack-enhanced-shaders.ps1 -Out <folder>                                                      into that folder (for docs\bf2ce\content\dx12-enhanced)
#        pack-enhanced-shaders.ps1 -Out <folder> -Grey                                                only 2026 realistic, as a view for measuring: things show their light without texture (OpenBF2_RealLight.hlsli)
param([string]$Game = "", [string]$Out = "", [switch]$OnHold, [switch]$Grey)
if (-not $Game -and -not $Out) { throw "give -Out <folder> or -Game <game folder>" }
$mod = if ($Out) { (Resolve-Path $Out).Path } else { Join-Path $Game "mods\$(if ($env:ENHANCED_MOD) { $env:ENHANCED_MOD } else { 'bf2ce-enhanced' })" }
$tiers = @(
  @{ Tier = 2005; Name = "2005_vanilla" },
  @{ Tier = 2026; Name = "2026_realistic_sm5"; Realism = 1 },
  @{ Tier = 2026; Name = "2026_realistic_sm6"; Realism = 1; Model = 6 },
  @{ Tier = 2026; Name = "2026_faithful" }
)
if ($OnHold) { $tiers += @{ Tier = 2010; Name = "2010_vanillaplus" }, @{ Tier = 2015; Name = "2015_vanillaplusplus" }, @{ Tier = 2020; Name = "2020_modern" } }
if ($Grey) {
  if (-not $Out) { throw "-Grey needs -Out: never put the measuring view into a mod that is played" }
  $tiers = @($tiers | Where-Object { $_.Name -eq "2026_realistic_sm5" })
}
# Manifest: lowest tier (the year) that ships the file. Files not listed default to 2026 only, so a new file never leaks into a lower tier by accident.
$min = @{
  "OpenBF2_Strength.fxh" = 2005; "OpenBF2_RadialFog.hlsli" = 2010; "OpenBF2_Tangent.hlsli" = 2010; "OpenBF2_WaterLook.fxh" = 2010; "openbf2_waterbase_enhanced.fx" = 2010; "openbf2_waterwaves.fxh" = 2010; "openbf2_waterbase.fx" = 2010; "openbf2_waterbase_xpack.fx" = 2010;
  "OpenBF2_ManyLightsTex.hlsli" = 2015; "OpenBF2_ManyLightsApply.hlsli" = 2015; "obf2_bf2_Particles.fx" = 2015; "obf2_bf2_SkyDome.fx" = 2010; "obf2_bf2_RoadCompiled.fx" = 2015; "obf2_bf2_RaShaderRoad.fx" = 2015; "obf2_bf2_RaShaderRoadDetail.fx" = 2015; "obf2_bf2_RaShaderRoadDetailNoBlend.fx" = 2015; "obf2_bf2_Decals.fx" = 2015; "openbf2_polish.fx" = 2015; "openbf2_bloom.fx" = 2015; "openbf2_shockwave.fx" = 2020; "openbf2_air.fx" = 2020; "OpenBF2_Mirror.hlsli" = 2020; "OpenBF2_Surface.hlsli" = 2020; "OpenBF2_SpecularAA.hlsli" = 2020; "OpenBF2_Wind.hlsli" = 2015; "OpenBF2_SoftSmoke.hlsli" = 2020; "OpenBF2_SmokeLayers.hlsli" = 2020;
  "obf2_bf2_RaShaderLeaf.fx" = 2015; "RaShaderLeafOGShadowed.fx" = 2015; "RaShaderTrunkOGShadowed.fx" = 2015;
  "openbf2_heathaze.fx" = 2015; "openbf2_gtao.fx" = 2020; "openbf2_sunhaze.fx" = 2020; "openbf2_sightblur.fx" = 2020; "openbf2_sightglass.fx" = 2020; "openbf2_fogvolume.fx" = 2020; "OpenBF2_CloudShade.hlsli" = 2020; "OpenBF2_ScreenPicture.hlsli" = 2020; "OpenBF2_Parallax.hlsli" = 2020; "OpenBF2_RoundEnds.hlsli" = 2020; "OpenBF2_GroundPattern.hlsli" = 2020; "OpenBF2_FarRelief.hlsli" = 2020; "OpenBF2_GroundFilter.hlsli" = 2020; "OpenBF2_RoadFilter.hlsli" = 2020; "OpenBF2_CellTurn.hlsli" = 2015; "OpenBF2_WetGround.hlsli" = 2020; "OpenBF2_SoftShadow.hlsli" = 2020; "OpenBF2_WaterMirror.hlsli" = 2020; "OpenBF2_WaterFoam.hlsli" = 2020; "OpenBF2_WaterWake.hlsli" = 2020; "OpenBF2_ShoreWet.hlsli" = 2020; "OpenBF2_PlantLight.hlsli" = 2020; "openbf2_watersource.fx" = 2020; "obf2_bf2_RaShaderTrunkOG.fx" = 2020; "obf2_bf2_RaShaderTrunkSTMDetail.fx" = 2020; "openbf2_dof.fx" = 2020;
  "obf2_bf2_TerrainShader_Hi.fx" = 2010; "obf2_xpack_TerrainShader_Hi.fx" = 2010; "obf2_bf2_RaShaderSTM.fx" = 2010; "obf2_xpack_RaShaderSTM.fx" = 2010; "obf2_bf2_RaShaderBM.fx" = 2020; "obf2_bf2_RaShaderSM.fx" = 2020; "obf2_bf2_SkinnedMesh.fx" = 2010; "obf2_bf2_Undergrowth.fx" = 2015; "obf2_bf2_StaticMesh.fx" = 2015; "obf2_bf2_MeshParticleMesh.fx" = 2015; "obf2_bf2_NonScreenAlignedParticles.fx" = 2015; "obf2_bf2_Trail.fx" = 2015; "obf2_xpack_SkinnedMesh.fx" = 2010
}
# Prepared files that no code uses yet (they wait for the readable scene depth or a float target). They are in no zip. Take a file off this list when its pass is connected.
$waiting = @("openbf2_cull.hlsl", "openbf2_hdr.fx", "openbf2_lighttiles.hlsl", "openbf2_sprites.hlsl", "OpenBF2_PostFx.hlsli", "OpenBF2_Shadows.hlsli")
$water = if ($env:OBF2_WATER_SHADERS) { $env:OBF2_WATER_SHADERS } else { Join-Path $PSScriptRoot "..\..\..\Code\BF2\RendDX9\Shaders" }   # the variable: tune.py packs from a copy outside the worktree
if (-not (Test-Path (Join-Path $water 'openbf2_waterbase.fx'))) { Write-Error "the water shaders are not in $water"; exit 1 }
#    # the water files of the real-water branch; openbf2_waterbase_enhanced.fx includes the waves file
$files = Get-ChildItem -Path $PSScriptRoot, $water -File | Where-Object { $_.Extension -in '.fx', '.fxh', '.dfx', '.hlsl', '.hlsli' -and $_.Name -notin $waiting }
# AMD's FSR 3.1 (MIT). Not effects: the DX12 layer compiles them itself (Platform/Gfx11/upscale/Fsr3.cpp). All in one folder of the zip; none is in $min, so they are in the zips of 2026 only.
$fsr = if ($env:OBF2_FSR_SHADERS) { $env:OBF2_FSR_SHADERS } else { Join-Path $PSScriptRoot "..\..\..\Code\BF2\External\FidelityFX" }
$fsrFiles = @(Get-ChildItem -Path $fsr -File -Recurse -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in '.h', '.hlsl' })
if ($fsrFiles.Count -eq 0) { throw "the FSR shaders are not in $fsr" }
$files = @($files) + $fsrFiles | Sort-Object Name
# Every override must hold its proof marker, or the renderer cannot tell that it is in use.
foreach ($f in $files | Where-Object { $_.Name -like 'obf2_*.fx' }) {
  $marker = "int OBF2_Active_" + $f.BaseName.Substring(5) + " = OBF2_TIER;"
  if (-not (Select-String -Path $f.FullName -SimpleMatch -Pattern $marker -Quiet)) { throw "$($f.Name) has no marker '$marker': run add-active-markers.py" }
}
# Every file that the renderer looks for must be here. Without this test the zip is packed and the game takes the original file (the log says "missing, stock file used").
$table = Join-Path $PSScriptRoot "..\..\..\Code\BF2\Geom\EnhancedShaderRedirect.cpp"      # not there when tune.py packs from a copy
if (Test-Path $table) {
  foreach ($name in [regex]::Matches((Get-Content -Raw $table), '"([a-z0-9_]+\.fx)"') | ForEach-Object { "obf2_bf2_" + $_.Groups[1].Value } | Sort-Object -Unique) {
    if ($files.Name -notcontains $name) { throw "$name is missing. The fog files are made from the game: add-radial-fog.py --stock <Shaders_client of bf2>, then add-active-markers.py" }
  }
}
foreach ($t in $tiers) {
  $zip = Join-Path $mod ("openbf2_shaders_{0}_client.zip" -f $t.Name)
  $stage = Join-Path $env:TEMP ("obf2tier_{0}" -f $t.Name)
  if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
  New-Item -ItemType Directory -Path $stage | Out-Null
  $mine = @($files | Where-Object { $m = 2026; if ($min.ContainsKey($_.Name)) { $m = $min[$_.Name] }; $m -le $t.Tier })
  # Stamp = SHA-256 over "name hash" of every file in the zip, first 16 digits.
  $list = ($mine | ForEach-Object { "$($_.Name.ToLowerInvariant()) $((Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash)" }) -join "`n"
  $sha = [System.Security.Cryptography.SHA256]::Create()
  $stamp = -join ($sha.ComputeHash([System.Text.Encoding]::ASCII.GetBytes("$($t.Name)$(if ($Grey) { ' grey' })`n$list"))[0..7] | ForEach-Object { $_.ToString("x2") })
  $overrides = @($mine | Where-Object { $_.Name -like 'obf2_*.fx' } | ForEach-Object { "// override $($_.Name)" })
  # The renderer reads the lines "// tier", "// shader model", "// content" and "// override" (Code/BF2/Geom/EnhancedShaderRedirect.cpp, loadLocked). Keep their form.
  Set-Content -Path (Join-Path $stage "OpenBF2_Tier.fxh") -Encoding ASCII -Value (@(
    "// generated by pack-enhanced-shaders.ps1 ($($t.Name))", "// tier $($t.Tier)", "// realism $([int]$t.Realism)") + $(if ($t.Model) { @("// shader model $($t.Model)") } else { @() }) + @("// content $stamp") + $overrides + @(
    "// Needs RaDefines.fx (via RaCommon.fx) included first: OBF2_SM5 is 1 only on the DX11/DX12 layer. On D3D9 every tier acts as 2005.",
    "#ifndef OBF2_TIER_FXH", "#define OBF2_TIER_FXH", "#if OBF2_SM5", "#define OBF2_TIER $($t.Tier)", "#define OBF2_REALISM $([int]$t.Realism)", $(if ($Grey) { "#define OBF2_GREY 1" } else { "// played version" }), "#else", "#define OBF2_TIER 2005", "#endif",
    "#include ""shaders/OpenBF2_Strength.fxh""", "#endif"))
  foreach ($f in $mine) { Copy-Item $f.FullName $stage }
  if (Test-Path $zip) { Remove-Item $zip -ErrorAction Stop }      # stops here when a program holds the file: never report an old zip as packed
  Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip
  Remove-Item $stage -Recurse -Force
  Write-Host ("packed {0} files ({1} overrides, content {2}) into {3}" -f ($mine.Count + 1), $overrides.Count, $stamp, $zip)
}
# remove stale zips of earlier steps (own files, inside the mod)
$stale = Join-Path $mod "openbf2_shaders_2009_vanillaplus_client.zip"
if (Test-Path $stale) { Remove-Item $stale; Write-Host "removed stale 2009 zip" }
$old = Join-Path $mod "openbf2_enhanced_shaders_client.zip"
if (Test-Path $old) { Remove-Item $old; Write-Host "removed old openbf2_enhanced_shaders_client.zip" }
