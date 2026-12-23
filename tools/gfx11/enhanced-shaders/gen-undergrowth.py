#!/usr/bin/env python3
"""Generates obf2_bf2_Undergrowth.fx from the stock bf2 Undergrowth.fx: tier 2015+ on DX11/DX12 adds the effect flash lights (explosions, muzzle flashes) to the grass lighting.
Legacy per-vertex point lights stay exactly as they are (no double light); alpha is untouched (no visibility change). xpack Undergrowth is NOT changed (its dynamic lights live in the accumulation buffer).
Usage: python gen-undergrowth.py "<Unzipped Battlefield 2>" """
import os, sys
here = os.path.dirname(os.path.abspath(__file__)); game = sys.argv[1]
def read(p): return open(p, newline='').read().replace('\r\n', '\n')
def write(p, t): open(p, 'w', newline='').write(t.replace('\n', '\r\n'))
t = read(os.path.join(game, 'bf2', 'shaders_client', 'Undergrowth.fx'))
def rep(a, b, n=1):
    global t
    assert t.count(a) == n, (a[:60], t.count(a))
    t = t.replace(a, b)
GUARD = '#if OBF2_TIER >= 2015 && OBF2_SM5\n'
rep('#include "shaders\\racommon.fx"\n', '#include "shaders\\racommon.fx"\n#include "shaders/RaDefines.fx"\n#include "shaders/OpenBF2_Tier.fxh"\n' + GUARD + '#include "shaders/OpenBF2_ManyLightsApply.hlsli"\n#endif\n')
# interpolants (TEXCOORD4/5 are free in both structs)
s = t.index('struct VS2PS\n{'); e = t.index('};', s)
t = t[:e] + GUARD + '    float3 OBF2WPos : TEXCOORD4;\n    float4 OBF2Clip : TEXCOORD5;\n#endif\n' + t[e:]
s = t.index('struct VS2PS_Simple\n{'); e = t.index('};', s)
t = t[:e] + GUARD + '    float3 OBF2WPos : TEXCOORD4;\n    float4 OBF2Clip : TEXCOORD5;\n#endif\n' + t[e:]
POS = '\toutdata.Pos = mul(pos, worldViewProj);\n'
SET = POS + GUARD + '\toutdata.OBF2WPos = pos.xyz;\n\toutdata.OBF2Clip = outdata.Pos;\n#endif\n'
for fn, nxt in (('VS2PS VShader(', 'float4 PShader('), ('VS2PS_Simple VShader_Simple(', 'VS2PS_ZOnly VShader_ZOnly_Simple(')):
    a = t.index(fn); b = t.index(nxt, a)
    body = t[a:b]
    assert body.count(POS) == 1, fn
    t = t[:a] + body.replace(POS, SET) + t[b:]
# 2020+: darker roots, and light through the blades towards the sun (one factor for all light, one for the sun light)
G20 = '#if OBF2_TIER >= 2020 && OBF2_SM5\n'
rep('#include "shaders/OpenBF2_ManyLightsApply.hlsli"\n#endif\n', '#include "shaders/OpenBF2_ManyLightsApply.hlsli"\n#endif\n' + G20 + '''float4 OBF2SunDirection;       // from the sun to the scene, world space (Geom/EnhancedTextures.cpp)
// x = all light: the roots stand in the shade of the plants around them, the tips are free. Height above the ground in metres, so high bushes keep the stock light above 1.5 m.
// y = sun light: seen towards the sun the blades let light through. The alpha is not touched: nobody is easier or harder to see through grass.
float2 obf2GrassLight(float height, float3 fromCamera)
{
	float tip = saturate(height / OBF2_GRASS_HEIGHT);
	float shade = lerp(1.0 - OBF2_GRASS_ROOT, 1.0 + OBF2_GRASS_ROOT * 0.6, tip);
	shade = lerp(shade, 1.0, saturate(height - 0.5));
	float toSun = saturate(dot(normalize(fromCamera), -normalize(OBF2SunDirection.xyz)));
	toSun *= toSun;
	return float2(shade, 1.0 + OBF2_GRASS_SUN * toSun * toSun * tip);
}
#endif
''')
t = t.replace('    float4 OBF2Clip : TEXCOORD5;\n#endif\n', '    float4 OBF2Clip : TEXCOORD5;\n#endif\n' + G20 + '    float2 OBF2Grass : TEXCOORD6;\n#endif\n')
t = t.replace('\toutdata.OBF2Clip = outdata.Pos;\n#endif\n', '\toutdata.OBF2Clip = outdata.Pos;\n#endif\n' + G20 + '\toutdata.OBF2Grass = obf2GrassLight(indata.Pos.y / 32767 * posOffsetAndScale.w, pos.xyz - cameraPos);\n#endif\n')
rep('\tterrainColor.rgb = base.rgb * terrainColor.rgb * terrainLight.rgb * 2;\n',
    G20 + '\tterrainLight += terrainLightMap.y * vSunColor * terrainShadow * 2 * (indata.OBF2Grass.y - 1.0);\n\tterrainLight *= indata.OBF2Grass.x;\n#endif\n' + '\tterrainColor.rgb = base.rgb * terrainColor.rgb * terrainLight.rgb * 2;\n')
# the simple form has sun and sky light in one value while there is no shadow map, so the sun factor counts for both there
rep('\t\tcolor = base * indata.TerrainColor * light * 2;\n', G20 + '\t\tlight += indata.SunLight * terrainShadow * (indata.OBF2Grass.y - 1.0);\n\t\tlight *= indata.OBF2Grass.x;\n#endif\n\t\tcolor = base * indata.TerrainColor * light * 2;\n')
rep('\t\tcolor = base * indata.TerrainColor * 2;\n', '\t\tcolor = base * indata.TerrainColor * 2;\n' + G20 + '\t\tcolor *= indata.OBF2Grass.x * indata.OBF2Grass.y;\n#endif\n')
# cloud shadows (2020+): the sun part only
INC = G20 + '#include "shaders/OpenBF2_CloudShade.hlsli"\n#endif\n'
rep(G20 + 'float4 OBF2SunDirection;', INC + G20 + 'float4 OBF2SunDirection;')
rep('\tfloat4 terrainShadow;\n', G20 + '\tterrainLightMap.y *= OBF2_CloudShade(indata.OBF2WPos);\n#endif\n\tfloat4 terrainShadow;\n')
rep('\tfloat3 light = 0;\n\n\tlight += indata.TerrainLightmap.z * vGIColor;\n', G20 + '\tindata.TerrainLightmap.y *= OBF2_CloudShade(pos.xyz);\n#endif\n\tfloat3 light = 0;\n\n\tlight += indata.TerrainLightmap.z * vGIColor;\n')
# pixel shaders
rep('\tfloat3 terrainLight = (terrainLightMap.y * vSunColor * terrainShadow + pointColor) * 2 + (terrainLightMap.z * vGIColor);\n',
    GUARD + '\t// Effect flash lights only (zero while the switch is off); scatter term (no normal). Units of the retail point-light pass.\n\tpointColor += OBF2_FlashLightsAtWorld(indata.OBF2WPos, float3(0, 0, 0), indata.OBF2Clip);\n#endif\n'
    + '\tfloat3 terrainLight = (terrainLightMap.y * vSunColor * terrainShadow + pointColor) * 2 + (terrainLightMap.z * vGIColor);\n')
rep('\tvec4 outcol;\n\toutcol.rgb = color;\n', GUARD + '\tcolor += base.rgb * OBF2_FlashLightsAtWorld(indata.OBF2WPos, float3(0, 0, 0), indata.OBF2Clip) * 2;\n#endif\n\tvec4 outcol;\n\toutcol.rgb = color;\n')
# wind (2015+): one function for the sway in all four vertex shaders, so the depth pass and the colour pass agree
SWAY = 'swayOffsets[indata.Packed.z*255].xy * indata.Packed.y * 3.0f'
assert t.count('pos.xz += ' + SWAY + ';') == 4 and t.count('struct VS2PS\n') == 1
t = t.replace('pos.xz += ' + SWAY + ';', 'pos.xz += OBF2_GRASS_SWAY(' + SWAY + ', indata);')
t = t.replace('struct VS2PS\n', '''// Movement of a grass vertex. The gust is read at the foot of the plant (Pos.w holds only its height, so the place is the vertex itself: a plant is under 1 m wide, a gust 11 m or more).
#if OBF2_TIER >= 2015 && OBF2_SM5
	#include "shaders/OpenBF2_Wind.hlsli"
	#define OBF2_GRASS_SWAY(old, v) OBF2_WindGrass(old, v.Pos.xyz / 32767 * posOffsetAndScale.w + posOffsetAndScale.xyz)
#else
	#define OBF2_GRASS_SWAY(old, v) old
#endif

struct VS2PS
''')
write(os.path.join(here, 'obf2_bf2_Undergrowth.fx'), '// bf2ce-enhanced override of retail 1.50 (bf2) Undergrowth.fx (generated by gen-undergrowth.py): effect flash lights on grass and wind, tier 2015+; darker roots and sun through the blades, 2020+.\n' + t)
print('ok')
