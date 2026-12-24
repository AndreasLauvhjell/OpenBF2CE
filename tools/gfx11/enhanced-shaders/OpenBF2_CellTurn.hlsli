// The turn of the three ground cells round this pixel (switch openbf2.gfx.enhanced.groundTiling, OpenBF2_GroundPattern.hlsli). x = cosine, y = sine of the angle, (1, 0) = not turned. Own code.
// Everything that reads the ground texture through the cells uses it: the colour, the blurred colour and the height. Stones, their light and their depth then turn together.
#ifndef OBF2_CELLTURN_HLSLI
#define OBF2_CELLTURN_HLSLI
static float2 obf2Turn1 = float2(1.0, 0.0), obf2Turn2 = float2(1.0, 0.0), obf2Turn3 = float2(1.0, 0.0);
float2 obf2Turned(float2 v, float2 turn) { return float2(v.x * turn.x - v.y * turn.y, v.x * turn.y + v.y * turn.x); }
#endif
