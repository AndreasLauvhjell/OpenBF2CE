// [TEMP] [CHOSEN, not recovered] Ladder/zipline input and force replay access.
#pragma once
#include "../../BF2/Game/Objects/Game/LadderContainer.h"
#include "../../BF2/Game/Objects/Game/ZiplineContainer.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRopeContainer.h"
namespace retail_seam {
struct GrappleInputState {
    float use,action,throttle,delay; // ELF +400/+404/+408/+414
    dice::hfe::world::GrapplingHookRope* rope; // +3C8
    dice::hfe::world::Soldier* soldier; // +3CC
    dice::hfe::world::RopeLink* segment; // +3D0
    unsigned int index; // +3D4
    dice::hfe::Vec3 initial,detach; // +3E4/+3F0
};
GrappleInputState grappleInputState(const dice::hfe::world::GrapplingHookRopeContainer&);
void setGrappleInputState(dice::hfe::world::GrapplingHookRopeContainer&,const GrappleInputState&);
struct ZiplineInputState { float action,use,throttle,force; }; // ELF +3C4/+3C8/+3CC/+448
ZiplineInputState ziplineInputState(const dice::hfe::world::ZiplineContainer&);
void setZiplineInputState(dice::hfe::world::ZiplineContainer&,ZiplineInputState);
// ELF +3C0/+42C: borrowed line and last soldier position for _enter replay.
void setZiplineEntry(dice::hfe::world::ZiplineContainer&,dice::hfe::world::Zipline*);
dice::hfe::Vec3 ziplineLastSoldierPosition(const dice::hfe::world::ZiplineContainer&);
float& ladderInputForce(dice::hfe::world::LadderContainer&); // ELF +3F4
void setLadderEntry(dice::hfe::world::LadderContainer&,dice::hfe::world::Ladder*); // +3C0
}
