// OpenBF2: the picture of the frame before, for everything that follows a ray through the screen: mirrors (OpenBF2_StreetMirror.hlsli, OpenBF2_WetGround.hlsli) and the short shadows of lamps
// (OpenBF2_LampContact.hlsli). Own code. openbf2_watersource.fx draws it just before the water: the world without water, smoke and the weapon, at half size.
//
//   OBF2StreetSource      rgb = the world one frame ago, a = distance along the view in metres
//   OBF2StreetMirror[7]   0..2: rows x, y, w of the camera of that frame, dot(row, float4(world, 1));  3: x = strength of streetMirror (0 = off), y, z = size of the picture (0 = there is none),
//                         w = strength of lampContact (0 = off);  4: the fog of the map as calcFog has it;  5: its colour, w = least clear part
//                         6: x = -1 finer, 0 = as usual, 1, 2 = cheaper (switch mirrorDetail)
#ifndef OBF2_SCREENPICTURE_HLSLI
#define OBF2_SCREENPICTURE_HLSLI

float4 OBF2StreetMirror[7];
texture OBF2StreetSource;
sampler OBF2StreetSampler = sampler_state { Texture = (OBF2StreetSource); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// A place in the world: x, y as the camera of that picture projects it (not yet divided), z = distance along the view
float3 obf2PictureClip(float3 place) { return float3(dot(OBF2StreetMirror[0], float4(place, 1)), dot(OBF2StreetMirror[1], float4(place, 1)), dot(OBF2StreetMirror[2], float4(place, 1))); }
float3 obf2PictureWay(float3 way) { return float3(dot(OBF2StreetMirror[0].xyz, way), dot(OBF2StreetMirror[1].xyz, way), dot(OBF2StreetMirror[2].xyz, way)); }
float2 obf2PictureAt(float3 clip) { return float2(clip.x / clip.z * 0.5 + 0.5, 0.5 - clip.y / clip.z * 0.5); }
#endif
