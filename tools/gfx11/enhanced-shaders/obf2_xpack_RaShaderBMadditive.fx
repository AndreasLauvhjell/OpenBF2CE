// bf2ce-enhanced override of RaShaderBMadditive.fx (xpack): the fog (add-radial-fog.py --stock) and the edge of the glow round lamps.
#define OBF2_KEEP_PS1 1   // see OpenBF2_Strength.fxh
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#if OBF2_TIER > 2005
int OBF2_Active_xpack_RaShaderBMadditive = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog

#include "mods/xpack/shaders/RaCommon.fx"
#include "mods/xpack/shaders/RaShaderBMCommon.fx"

string GenerateStructs[] =
{
	"reqVertexElement",
	"GlobalParameters",
	"TemplateParameters",
	"InstanceParameters"
};

string reqVertexElement[] = {
	"Position",
	"Normal",
	"Bone4Idcs",
	"TBase2D"
};

string GlobalParameters[] = {
	"ViewProjection"
};

string TemplateParameters[] = {
	"DiffuseMap"
};

string InstanceParameters[] = {
	"GeomBones",
	"Transparency"
};

struct VS_IN
{
	vec4 Pos			: POSITION;
//	vec3 Normal			: NORMAL;
	vec4 BlendIndices	: BLENDINDICES;  
	vec4 Tex			: TEXCOORD0;
};


struct VS_OUT
{
	vec4 Pos				: POSITION0;
	vec4 Tex				: TEXCOORD0;
	scalar Fog				: FOG;
};

VS_OUT vs(VS_IN indata)
{
	VS_OUT Out = (VS_OUT)0;
 
 	int4 IndexVector = D3DCOLORtoUBYTE4(indata.BlendIndices);
	int IndexArray[4] = (int[4])IndexVector;
	
	Out.Pos	= vec4(mul(indata.Pos, GeomBones[IndexArray[0]]), 1);
	Out.Pos	= mul(Out.Pos, ViewProjection);
	Out.Fog = calcFog(OBF2_FogWay(Out.Pos));
	Out.Tex = indata.Tex;

	return Out;
}


float4 ps(VS_OUT indata) : COLOR
{
	vec4 outCol = tex2D(DiffuseMapSampler, indata.Tex);
	outCol.rgb *= Transparency;
#if OBF2_TIER >= 2026 && OBF2_SM5
	// The glow round a lamp is still an eighth of white at 0.7 of its radius and falls to nothing within 15 cm: a disc with an edge. The dim part fades sooner here, the bright middle stays.
	float glow = max(outCol.r, max(outCol.g, outCol.b));
	outCol.rgb *= glow / (glow + 0.15) * 1.15;
#endif
	return outCol;
}

technique defaultTechnique
{
	pass P0
	{
		vertexShader	= compile vs_1_1 vs();
		pixelShader		= compile ps_1_3 ps();

#ifdef ENABLE_WIREFRAME
		FillMode		= WireFrame;
#endif
		ColorWriteEnable	= RED|GREEN|BLUE;		
		ZFunc = ALWAYS;
		ZWriteEnable = FALSE;
		AlphaTestEnable 	= TRUE;
		AlphaRef			= 0;
		AlphaFunc 			= GREATER;
		AlphaBlendEnable	= TRUE;
		SrcBlend 			= ONE;//SRCALPHA;
		DestBlend 			= ONE;//INVSRCALPHA;
	}
}
