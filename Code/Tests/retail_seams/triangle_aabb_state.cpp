// [TEMP] [CHOSEN, not recovered] Include the real TU without replacing any body.
#include "../../BF2/Math/TriangleToAABBIntersection.cpp"
#include "triangle_aabb_state.h"
namespace retail_seam {
int trianglePlaneBoxOverlap(float* normal,float distance,float* halfSize)
{ return dice::hfe::planeBoxOverlap(normal,distance,halfSize); }
}
