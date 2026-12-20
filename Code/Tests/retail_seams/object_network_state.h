// [TEMP] [CHOSEN, not recovered] Owned replication rings for recorded state replay.
#pragma once
#include "soldier_network_state.h"
namespace retail_seam {
dice::hfe::SimpleObjectNetworkable::UPDATE* simpleObjectNetworkUpdates(dice::hfe::SimpleObjectNetworkable&);
dice::hfe::RotationalBundleNetworkable::Record* rotationNetworkUpdates(dice::hfe::RotationalBundleNetworkable&);
unsigned& rotationNetworkMask(dice::hfe::RotationalBundleNetworkable&);
dice::hfe::EngineNetworkable::Record* engineNetworkUpdates(dice::hfe::EngineNetworkable&);
dice::hfe::GenericProjectileNetworkable::Record* projectileNetworkUpdates(dice::hfe::GenericProjectileNetworkable&);
struct ProjectileNetworkTuning { float lerpTime,minimumDelay; };
ProjectileNetworkTuning exchangeProjectileNetworkTuning(const ProjectileNetworkTuning&);
}
