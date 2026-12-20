// [TEMP] [CHOSEN, not recovered] Access only; replay calls the production body.
#include "camera_network_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using CameraRing=dice::hfe::FreeCameraNetworkable::Record*;
RETAIL_MEMBER(CameraRecords,dice::hfe::FreeCameraNetworkable,CameraRing,m_records)
} using namespace access;
dice::hfe::FreeCameraNetworkable::Record* cameraNetworkUpdates(dice::hfe::FreeCameraNetworkable& n)
{ return n.*member(CameraRecords{}); }
}
