# ShaderCompare

Offline test: do the converted shaders draw the same pixels as the original ps_1_x shaders?

Run `run-shadercompare.bat` (or `python -B shadercompare.py`). Python 3 with numpy and Pillow, plus the DirectX 9
runtime (d3dx9_31.dll, d3dx9_43.dll). The game is not started. It takes a few minutes.

- Side A: retail shaders (from the game zips), d3dx9_31. Side B: corrected shaders
  (`META\resources\shaders-pure-43`), d3dx9_43. Ra files pick the profile in the engine's order.
- Both sides draw the same quad with the same textures, constants, vertex colours and texture coordinates.
  The engine's vertex shaders are not run. Only the pixel shader is compared.
- Data sets: `unit` (0..1), `signed` (-1..1), `over` (-2..4), three random seeds each.
- Status: PASS, FAIL (differs by more than 4/255 in `unit`), RANGE (differs only with values outside 0..1,
  normally because ps_1_x clamps), SAME CODE, NO PS, NOT TESTED (with the reason).
- Options: `--only <text>`, `--out`, `--game`, `--mod`, `--corrected`, `--dll-a`, `--dll-b`.
- Output: `results.md`, `results.csv`, `results.json`, `images\` (A, B, difference x8; colour on top, alpha below;
  plus the shader assembly of both sides).

Limits: a PASS is for the tested define set only, not every permutation the engine builds. No REF device test.
