#!/usr/bin/env python3
"""Smoke, dust, trails and flying debris of "2026 realistic": sun and shade inside the smoke (OpenBF2_SmokeLight.hlsli, switch sunMap) and the lit fog before them (OpenBF2_LateFog.hlsli, switch
volumetricFog). Works on obf2_bf2_Particles.fx and on the files that gen-nonscreen.py, gen-trail.py and gen-meshparticle.py made: run it after them. A file that has the change is left alone.
Usage: python gen-smokeair.py"""
import os
here = os.path.dirname(os.path.abspath(__file__))
R = '#if OBF2_REALISM && OBF2_SM5\n'
E = '#endif\n'

def change(name, pairs):
    path = os.path.join(here, name)
    raw = open(path, encoding='latin-1', newline='').read()
    text = raw.replace('\r\n', '\n')
    if 'OpenBF2_LateFog.hlsli' in text:
        print('has it ', name)
        return
    for old, new, count in pairs:
        assert text.count(old) == count, (name, text.count(old), old[:90])
        text = text.replace(old, new)
    open(path, 'w', encoding='latin-1', newline='').write(text.replace('\n', '\r\n') if '\r\n' in raw else text)
    print('changed', name)

INCLUDE = '#include "shaders/OpenBF2_SmokeLight.hlsli"\n'
SUN = 'float4 OBF2SunDirection;       // from the sun to the scene, world space\n'

def vertex(phase):      # after the line that sets the fixed fog
    return (R + '\tOut.OBF2Fog = OBF2_LateFogAt(float3(dot(OBF2ClipToWorld[0].xyz, Out.HPos.xyw), dot(OBF2ClipToWorld[1].xyz, Out.HPos.xyw), dot(OBF2ClipToWorld[2].xyz, Out.HPos.xyw)),\n'
            '\t                             -OBF2SunDirection.xyz, Out.Fog, Out.OBF2Air.x);\n\tOut.Fog = OBF2_LateFogFixed(Out.Fog);\n\tOut.OBF2Air.y = ' + phase + ';\n' + E)

def values(first):      # two more values from the vertex to the pixel shader
    return R + '\tfloat4 OBF2Fog : TEXCOORD%d;   // OBF2_LateFogAt\n\tfloat2 OBF2Air : TEXCOORD%d;   // light on the dust in the air, another number for each picture\n' % (first, first + 1) + E

def fog(name): return R + '\t%s.rgb = OBF2_LateFog(%s.rgb, %s.OBF2Fog, %s.OBF2Air.x);\n' % (name, name, 'indata' if name == 'outColor' else 'input', 'indata' if name == 'outColor' else 'input') + E

# Round smoke
change('obf2_bf2_Particles.fx', [
    (INCLUDE, INCLUDE + '#include "shaders/OpenBF2_LateFog.hlsli"\n', 1),
    ('\t#define OBF2_SMOKESHAPE(input) obf2SmokeShape = OBF2_SmokeBall(input.OBF2Ball, input.OBF2ToSun.xyz, input.OBF2ToSun.w)\n',
     '\t// Not for fire (light factor 0) and not for the empty corners of a picture.\n'
     '\t#define OBF2_SMOKESHAPE(input) [branch] if (input.lightFactorAndAlphaBlend.a * input.lightFactorAndAlphaBlend.b * color.a > 0.002) { \\\n'
     '\t\tOBF2_SmokeLine(input.OBF2Clip, input.OBF2Air.y, input.OBF2WPos.w, OBF2_SoftSmokeBehind(input.OBF2Clip)); \\\n'
     '\t\tOBF2_SmokeBall(input.OBF2Ball, input.OBF2ToSun.xyz, input.OBF2ToSun.w); \\\n'
     '\t\tOBF2_SmokeRoom(input.OBF2Ball, input.OBF2Clip); }\n', 1),
    ('\tfloat3 OBF2ToSun : TEXCOORD7;\n#endif\n#endif\n', '\tfloat3 OBF2ToSun : TEXCOORD7;\n#endif\n#endif\n' + values(8), 1),
    (' \tOut.Fog = calcFog(Out.HPos.w); \t \n', ' \tOut.Fog = calcFog(Out.HPos.w); \t \n' + vertex('frac(dot(float3(input.randomSizeAlphaAndIntensityBlendFactor.x, uvOffsets.xy), float3(91.7, 37.3, 59.1)))'), 1),
    ('\tcolor.a *= input.lightFactorAndAlphaBlend.b * OBF2_SOFT(input);\n', '\tcolor.a *= input.lightFactorAndAlphaBlend.b * OBF2_SOFT(input);\n' + fog('color'), 3),
])

FLAT = ('[branch] if (%s * color.a > 0.002) { OBF2_SmokeLine(input.OBF2Clip, input.OBF2Air.y, 0.0, 1.0e6); OBF2_SmokePlace(); OBF2_SmokeRoom(float2(0.0, 0.0), input.OBF2Clip); }')
# Dust that lies flat
change('obf2_bf2_NonScreenAlignedParticles.fx', [
    (INCLUDE, INCLUDE + '#include "shaders/OpenBF2_LateFog.hlsli"\n' + SUN, 1),
    ('\tfloat4 OBF2Clip : TEXCOORD5;\n#endif\n', '\tfloat4 OBF2Clip : TEXCOORD5;\n#endif\n' + values(6), 1),
    ('\tOut.Fog = calcFog(Out.HPos.w); \t \n', '\tOut.Fog = calcFog(Out.HPos.w); \t \n' + vertex('frac(dot(float3(input.randomSizeAlphaAndIntensityBlendFactor.x, uvOffsets.xy), float3(91.7, 37.3, 59.1)))'), 1),
    ('\tcolor.rgb *= calcParticleLighting(', R + '\t' + FLAT % 'input.LMapIntOffsetAndLFactor.b * input.animBFactor.a' + '\n' + E + '\tcolor.rgb *= calcParticleLighting(', 2),
    ('\tcolor.a *= input.animBFactor.a;\n', '\tcolor.a *= input.animBFactor.a;\n' + fog('color'), 3),
])

# Stripes behind rockets and jets
trail = open(os.path.join(here, 'obf2_bf2_Trail.fx'), encoding='latin-1', newline='').read().replace('\r\n', '\n')
shape = next((line for line in trail.split('\n') if line.startswith('\t#define OBF2_SMOKESHAPE(input) obf2SmokeShape = float2(OBF2_SmokeBall(')), '')
change('obf2_bf2_Trail.fx', [
    (INCLUDE, INCLUDE + '#include "shaders/OpenBF2_LateFog.hlsli"\n', 1),
    (shape + '\n',
     '\t#define OBF2_SMOKESHAPE(input) [branch] if (input.lightFactorAndAlpha.a * input.lightFactorAndAlpha.b * color.a > 0.002) { \\\n'
     '\t\tOBF2_SmokeLine(input.OBF2Clip, input.OBF2Air.y, input.OBF2Radius, 1.0e6); \\\n'
     '\t\tOBF2_SmokeBall(float2(input.OBF2Tube.x, 0.0), float3(input.OBF2Tube.y, sqrt(saturate(1.0 - dot(input.OBF2Tube.yz, input.OBF2Tube.yz))), -input.OBF2Tube.z), 0.0); \\\n'
     '\t\tOBF2_SmokeRoom(float2(0.0, 0.0), input.OBF2Clip); }\n', 1),
    ('\tfloat3 OBF2Tube : TEXCOORD6;\n#endif\n', '\tfloat3 OBF2Tube : TEXCOORD6;\n#endif\n' + values(7).replace(E, '\tfloat OBF2Radius : TEXCOORD9;   // half of the width of the stripe in metres\n' + E), 1),
    ('\tOut.Fog = calcFog(Out.HPos.w); \t \t \t\t\t\t\t\t\n', '\tOut.Fog = calcFog(Out.HPos.w); \t \t \t\t\t\t\t\t\n' + vertex('0.5').replace(E, '\tOut.OBF2Radius = size * length(input.localCoords.xyz);\n' + E), 1),
    ('\tcolor.a *= input.lightFactorAndAlpha.b;\n', '\tcolor.a *= input.lightFactorAndAlpha.b;\n' + fog('color'), 3),
])

# Flying pieces
change('obf2_bf2_MeshParticleMesh.fx', [
    (INCLUDE, INCLUDE + '#include "shaders/OpenBF2_LateFog.hlsli"\n' + SUN, 1),
    ('\tfloat4 OBF2Clip : TEXCOORD4;\n#endif\n', '\tfloat4 OBF2Clip : TEXCOORD4;\n#endif\n' + values(5), 1),
    (' \t Out.Fog = calcFog(Out.HPos.w); \t \n', ' \t Out.Fog = calcFog(Out.HPos.w); \t \n' + vertex('0.5'), 1),
    ('\t// Many dynamic lights (scatter term), scaled', R + '\t' + (FLAT % 'indata.lightFactor.a').replace('input.', 'indata.').replace('color.a', 'outColor.a') + '\n' + E + '\t// Many dynamic lights (scatter term), scaled', 1),
    ('\t\n\treturn outColor;\n}\n\nfloat4 psAdditive', '\t\n' + fog('outColor') + '\treturn outColor;\n}\n\nfloat4 psAdditive', 1),
])
