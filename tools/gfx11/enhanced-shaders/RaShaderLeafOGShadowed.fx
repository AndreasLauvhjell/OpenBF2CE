// bf2ce-enhanced: LeafOG with the dynamic sun shadow receiver. NEW name; the stock LeafOG is untouched. The engine switches a cell to this shader
// only while openbf2.gfx.enhanced.shadowOvergrowth is on (Geom/Overgrowth/OvergrowthShadowReceiver.cpp). Shadowed recipe as RaShaderLeafShadowed.fx.
#define OVERGROWTH
#define _HASSHADOW_ 1
#define _CUSTOMSHADOWSAMPLER_ s1
#undef PSVERSION
#define PSVERSION 20
#include "shaders/obf2_bf2_RaShaderLeaf.fx"
