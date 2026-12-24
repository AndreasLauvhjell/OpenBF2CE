#!/usr/bin/env python3
"""Fog by the real distance to the camera (OpenBF2_RadialFog.hlsli). Safe to repeat.

add-radial-fog.py
    changes calcFog(X.Pos.w) to calcFog(OBF2_FogWay(X.Pos)) in every override of this folder and adds the include. The road pieces of gen-road.py have large triangles: their fog moves to the pixel
    shader (OBF2_FogCorner, OBF2_FogHere). Run it again after any gen-*.py, before add-active-markers.py.
add-radial-fog.py --stock <folder with the shaders of the original game> --game bf2|xpack
    makes the overrides that exist only for this change (STOCK below) from the files of that game; the hills round the level get gullies too (OpenBF2_FarRelief.hlsli). Run add-active-markers.py afterwards."""
import argparse, glob, os, re
here = os.path.dirname(os.path.abspath(__file__))
# Not RaShader2DifDet.fx: only the expansion pack has it, and it calls calcFog with two arguments, which no shader file has, so it never compiled.
STOCK = ['TerrainShader_Shared.fx', 'RaShaderBMadditive.fx', 'RaShader1Dif.fx', 'RaShader1Dif1BoneSkinned.fx']
CALL = re.compile(r'(?<!scalar )(?<!half )(?<!float )\bcalcFog\(\s*(\w+)\s*\.\s*(H?Pos)\s*\.\s*w\s*\)')
ROADS = ['obf2_bf2_RaShaderRoad.fx', 'obf2_bf2_RaShaderRoadDetail.fx', 'obf2_bf2_RaShaderRoadDetailNoBlend.fx']
RING = 'TerrainShader_Shared.fx'
INCLUDE = '#include "shaders/OpenBF2_RadialFog.hlsli"'

def change(text, name):
    text, count = CALL.subn(r'calcFog(OBF2_FogWay(\1.\2))', text)
    if not count or INCLUDE in text: return text, count
    tier = re.search(r'^#include "shaders/OpenBF2_Tier\.fxh"[^\r\n]*(\r?\n)', text, re.M)
    assert tier, name + ': no tier include'
    return text[:tier.end()] + INCLUDE + '   // switch radialFog' + tier.group(1) + text[tier.end():], count

def per_pixel(text, name):
    if 'OBF2_FogHere' in text: return text
    nl = '\r\n' if '\r\n' in text else '\n'
    for old, new in (('calcFog(OBF2_FogWay(Out.Pos));', 'OBF2_FogCorner(Out.Pos);      // with radialFog in the pixel shader'),
                     ('\treturn color;', '\tcolor.rgb = OBF2_FogHere(color.rgb, VsOut.OBF2Clip);      // switch radialFog' + nl + '#ifdef OBF2_GREY' + nl + '\tcolor.rgb = OBF2_LightOnly(color.rgb);' + nl + '#endif' + nl + '\treturn color;')):
        assert text.count(old) == 1, (name, old)
        text = text.replace(old, new)
    return text

def far_ring(text, name):
    """The hills round the level get gullies (OpenBF2_FarRelief.hlsli, switch farRelief). Only in the file of bf2."""
    if 'OBF2_FarRing' in text: return text
    nl = '\r\n' if '\r\n' in text else '\n'
    new = '#if OBF2_TIER >= 2020 && OBF2_SM5'
    for old, put in ((INCLUDE + '   // switch radialFog', INCLUDE + '   // switch radialFog\n' + new + '\n#include "shaders/OpenBF2_FarRelief.hlsli"   // switch farRelief\n#endif'),
                     ('    vec3\tBlendValue : TEXCOORD5;\n};', '    vec3\tBlendValue : TEXCOORD5;\n' + new + '\n    float3\tOBF2WPos : TEXCOORD6;\n    float3\tOBF2Nrm : TEXCOORD7;\n#endif\n};'),
                     (' \toutdata.Pos = mul(outdata.Pos, mViewProj);\n \toutdata.Fog = calcFog(OBF2_FogWay(outdata.Pos));\n\n \toutdata.Tex1 = yPlaneTexCord * vSTFarTexTiling.z;',
                      new + '\n\toutdata.OBF2WPos = outdata.Pos.xyz;\n\toutdata.OBF2Nrm = indata.Normal.y < 0.0 ? -indata.Normal : indata.Normal;      // these normals look down in the files of the levels\n#endif\n \toutdata.Pos = mul(outdata.Pos, mViewProj);\n \toutdata.Fog = calcFog(OBF2_FogWay(outdata.Pos));\n\n \toutdata.Tex1 = yPlaneTexCord * vSTFarTexTiling.z;'),
                     ('\tvec4 outColor = lowDetailmap * colormap * 4;\n', '\tvec4 outColor = lowDetailmap * colormap * 4;\n' + new + '\n\toutColor.rgb *= OBF2_FarRing(indata.OBF2WPos, normalize(indata.OBF2Nrm), max(length(ddx(indata.OBF2WPos.xz)), length(ddy(indata.OBF2WPos.xz))), lowComponent.z);      // switch farRelief\n#endif\n')):
        old, put = old.replace('\n', nl), put.replace('\n', nl)
        assert text.count(old) == 1, (name, old)
        text = text.replace(old, put)
    return text.replace('only the fog is changed (add-radial-fog.py --stock)', 'the fog, and the hills round the level (add-radial-fog.py)')

RING_LIGHT = '''#if OBF2_TIER >= 2020 && OBF2_SM5
// The ground of the level ends in a straight line, and the hills round it are another mesh. What the switches do to the light of the ground goes on here: else that line shows. 1 = as before.
// The colours of the hills are the colours of the ground times the light of the level, sky + sun * N.L. Checked in the files of ten levels: along the line the relation of the two pictures is that light, and in
// the rings of eight levels the paint follows N.L with the relation of sun and sky of the level (2026-12-24).
float3 obf2RingLight(float3 world, float3 normal)
{
	float3 look = float3(1.0, 1.0, 1.0);
#if HIGHTERRAIN
	// Large light and dark patches (switch groundTiling): obf2PatchLight of TerrainShader_Hi.fx for this place of the world. The scale of the level is there after its first frame.
	float2 at = world.xz * float2(vTexScale.x, vTexScale.z) / max(vScaleTransXZ.xy, 1.0) * (vFarTexTiling.z * 0.0713);
	float patches = 0.7 * (tex2D(sampler4Wrap, at).x - tex2D(sampler4Wrap, at + float2(0.37, 0.53)).x);
	if (OBF2GroundLook.x > 0.5) look *= clamp(1.0 + OBF2_GROUND_MACRO * patches, 0.82, 1.18);
#endif
	// Cloud shadows, and the light of sun and sky as on the ground (switches cloudShadows and realLight): the painted light goes out, the new one comes in.
	float lit = saturate(dot(normal, -normalize(OBF2SunDirection.xyz))), sun = lit * OBF2_CloudShade(world);
	float3 painted = 2 * lit * vSunColor.rgb + vGIColor.rgb, light = 2 * sun * vSunColor.rgb + vGIColor.rgb;
#if OBF2_REALISM
	[branch] if (OBF2RealLight[0].w > 0.0) light = OBF2_RealGround(light, sun, vGIColor.rgb, vSunColor.rgb, vGIColor.rgb);
#endif
	return look * (light + 0.001) / (painted + 0.001);
}
#endif

'''

def ground_filter(text, name):
    """The ground at a flat angle (OpenBF2_GroundFilter.hlsli)."""
    if 'OpenBF2_GroundFilter' in text: return text
    nl = '\r\n' if '\r\n' in text else '\n'
    new = '#include "shaders/OpenBF2_GroundFilter.hlsli"   // the ground at a flat angle' + nl
    old = '#include "shaders/OpenBF2_FarRelief.hlsli"   // switch farRelief' + nl
    if old not in text: old, new = INCLUDE + '   // switch radialFog' + nl, '#if OBF2_TIER >= 2020 && OBF2_SM5' + nl + new + '#endif' + nl
    assert text.count(old) == 1, name
    return text.replace(old, old + new)

def ring_light(text, name):
    """The light of the ground goes on over the hills. Only in the file of bf2."""
    if 'obf2RingLight' in text: return text
    nl = '\r\n' if '\r\n' in text else '\n'
    more = '\n#include "shaders/OpenBF2_CloudShade.hlsli"\n#if OBF2_REALISM\n#include "shaders/OpenBF2_RealLight.hlsli"\n#endif'
    for old, put in (('#include "shaders/OpenBF2_FarRelief.hlsli"   // switch farRelief', '#include "shaders/OpenBF2_FarRelief.hlsli"   // switch farRelief' + more),
                     ('vec4 Shared_PS_STNormal(', RING_LIGHT + 'vec4 Shared_PS_STNormal('),
                     ('lowComponent.z);      // switch farRelief\n', 'lowComponent.z);      // switch farRelief\n\toutColor.rgb *= obf2RingLight(indata.OBF2WPos, normalize(indata.OBF2Nrm));\n')):
        old, put = old.replace('\n', nl), put.replace('\n', nl)
        assert text.count(old) == 1, (name, old)
        text = text.replace(old, put)
    return text

p = argparse.ArgumentParser()
p.add_argument('--stock')
p.add_argument('--game', choices=['bf2', 'xpack'], default='bf2')
args = p.parse_args()
if args.stock:
    have = {f.lower(): f for f in os.listdir(args.stock)}
    for name in STOCK:
        if name.lower() not in have: print('not in this game', name); continue
        text = open(os.path.join(args.stock, have[name.lower()]), encoding='latin-1', newline='').read()
        text = re.sub(r'\bPixelShader(\s*\()', r'PixelShaderMain\1', text)      # PixelShader is a type in shader model 5: the pass of RaShader1Dif1BoneSkinned could not be linked
        nl = '\r\n' if '\r\n' in text else '\n'
        head = ['// bf2ce-enhanced override of %s (%s): only the fog is changed (add-radial-fog.py --stock).' % (name, args.game),
                '#define OBF2_KEEP_PS1 1   // see OpenBF2_Strength.fxh', '#include "shaders/RaDefines.fx"', '#include "shaders/OpenBF2_Tier.fxh"', '']
        text, count = change(nl.join(head) + text, name)
        if not count: print('no fog in ', name); continue
        if name == RING and args.game == 'bf2': text = ring_light(far_ring(text, name), name)
        if name == RING: text = ground_filter(text, name)
        open(os.path.join(here, 'obf2_%s_%s' % (args.game, name)), 'w', encoding='latin-1', newline='').write(text)
        print('made   %d ' % count, name)
else:
    for path in sorted(glob.glob(os.path.join(here, 'obf2_*.fx')) + glob.glob(os.path.join(here, 'RaShader*.fx'))):
        text = open(path, encoding='latin-1', newline='').read()
        new, count = change(text, os.path.basename(path))
        if os.path.basename(path) in ROADS: new = per_pixel(new, os.path.basename(path))
        if os.path.basename(path) == 'obf2_bf2_' + RING: new = ring_light(far_ring(new, os.path.basename(path)), os.path.basename(path))
        if os.path.basename(path).endswith('_' + RING): new = ground_filter(new, os.path.basename(path))
        if new != text:
            open(path, 'w', encoding='latin-1', newline='').write(new)
            print('changed %d ' % count, os.path.basename(path))
