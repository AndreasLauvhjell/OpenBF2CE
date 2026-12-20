// [TEMP] [CHOSEN, not recovered] Recorded gadget traversal state; borrowed riders stay borrowed.
#pragma once
#include "../../BF2/Game/Objects/Game/Zipline.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
namespace retail_seam {
using namespace dice::hfe::world;
dice::hfe::Vec3& ziplineStart(Zipline&); // ELF +164
dice::hfe::Vec3& ziplineEnd(Zipline&); // +170
std::list<ISoldier*>& ziplineSoldiers(Zipline&); // +13C
int& ziplineNetworkId(Zipline&); // +14C
int& ziplineRiders(Zipline&); // +188
bool& ziplineReversed(Zipline&); // +17C
bool& ziplineAttachmentLatch(Zipline&); // +18C
float& ziplineTimeout(Zipline&); // +184
std::list<ISoldier*>& grappleSoldiers(GrapplingHookRope&); // +13C
int& grappleNetworkId(GrapplingHookRope&); // +148
int& grappleRiders(GrapplingHookRope&); // +180
}
