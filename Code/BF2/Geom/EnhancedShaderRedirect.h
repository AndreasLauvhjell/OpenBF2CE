// [CHOSEN, not recovered] Include redirect, compiled-effect cache key and proof lines for the enhanced shader overrides (branch ce/feature/dx12-enhanced).
//
// The game has TWO shader systems, and each has its own include opener:
//   * ShaderManager effects (TerrainShader, SkinnedMesh, particles, sky, roads ...): Effect.cpp + ShaderManager.cpp smReadInclude (PE 0x10022610)
//   * Ra effects (static, bundled and skinned mesh permutations, leaves, trunks, water): Ra/EffectManager.cpp raIncludeOpen (PE 0x10037470)
// Both ask this file for a replacement.
//
// Vanilla shaders include "shaders/X", xpack shaders include "mods/xpack/shaders/X"; inside the archives both are the same virtual file (stripModPath), so
// an override with the same name would shadow both. This maps the two spellings to two different NEW names, so neither shadows a stock file:
//   shaders/X                 -> shaders/obf2_bf2_X
//   mods/xpack/shaders/X      -> mods/xpack/shaders/obf2_xpack_X
// for the files in the table (kRedirected in the .cpp). The caller probes that the target exists in a mounted archive and falls back to the stock
// path when it does not, so with no tier zip mounted (or the 2005 zip, which has no obf2_* files) nothing changes.
#pragma once
#include <string>

struct ID3DXEffect;

namespace dice { namespace hfe { namespace geom {

// Returns true and fills `target` (a path in the same spelling style as the input, before applyModPrefix) when `fileName` is in the table.
bool enhancedShaderCandidate(const std::string& fileName, std::string& target);
// Top-level effect files (loaded by compileEffectFile, not as an include), vanilla only: "mods/bf2/shaders/X" -> "mods/bf2/shaders/obf2_bf2_X" for the
// files in a second table (Particles.fx, SkyDome.fx). The xpack versions of those files differ and are not overridden. Caller probes the target.
bool enhancedTopLevelCandidate(const std::string& path, std::string& target);
bool enhancedTopLevelCandidateBoth(const std::string& path, std::string& target);   // also the per-game twins (soldier shader)

// True when `enginePath` can be opened (mounted archive or loose file). `enginePath` is the full spelling ("mods/bf2/shaders/X").
bool enhancedFileExists(const std::string& enginePath);

// One log line per different (opener, asked file) pair: which opener asked, what it got, FOUND or missing. `opener` is a string literal.
void enhancedLogRedirect(const char* opener, const std::string& asked, const std::string& target, bool found);

// True when the mounted tier zip replaces at least one Ra shader (static, bundled, skinned mesh or leaf). Cheap: one atomic read after the first call.
bool enhancedRaOverridesMounted();

// 1 when the mounted zip is "2026 realistic" (line "// realism 1" in its OpenBF2_Tier.fxh), else 0. One atomic read after the first call.
int enhancedTierRealism();
// Year of the mounted zip (line "// tier 2026"), 0 without one that replaces Ra shaders. One atomic read after the first call.
int enhancedTierYear();

// Extra part of the folder name of the compiled Ra effects (<home>/mods/<game>/cache/{adapter}_3153_<quality><tag>/). A compiled file there is used without
// looking at its sources (zip entries have no time stamp), so a changed tier or switch must have its own folder.
//   ""                        D3D9, no tier zip, the 2005 zip: the old folder, the old files
//   "_obf2_<year>_<hash>"     everything else; the hash covers OpenBF2_Tier.fxh (it holds a stamp over all files of the zip) and the water look defines
std::string enhancedEffectCacheTag();

// Proof that an override is really used. Every obf2_* file declares `int OBF2_Active_<file name without obf2_ and .fx> = OBF2_TIER;`. An effect that holds this
// parameter was compiled from the override, and its value is the tier the compiler saw (2005 there = OBF2_SM5 was not defined). Logs one line per override,
// the first time an effect with it is met: "[enhanced shaders] ACTIVE bf2_RaShaderSTM tier 2026 technique ... effect ...".
void enhancedNoteEffect(ID3DXEffect* effect, const char* system);
// Draw thread, once per view. When nothing new has come for a while: "[enhanced shaders] SUMMARY: 11 of 11 overrides active, tier 2026".
void enhancedSummaryTick();

} } }
