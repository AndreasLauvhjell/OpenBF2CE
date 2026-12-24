// Roads at a flat angle: the same filter as the ground beside them (OpenBF2_GroundFilter.hlsli). The original has an anisotropy of 4 (roads of the level) or 2 (road pieces) at most. Own code. [CHOSEN, not recovered]
// Include after RaDefines.fx and before the samplers of the road, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`. Only the state of the samplers that are there changes.
#undef FILTER_ROAD_MIP
#undef FILTER_ROAD_DIFF_MIN
#undef FILTER_ROAD_DIFF_MAG
#undef FILTER_ROAD_DIFF_MAX_ANISOTROPY
#undef FILTER_STM_DIFF_MIN
#undef FILTER_STM_DIFF_MAG
#undef FILTER_STM_DIFF_MAX_ANISOTROPY
#define FILTER_ROAD_MIP LINEAR
#define FILTER_ROAD_DIFF_MIN ANISOTROPIC
#define FILTER_ROAD_DIFF_MAG LINEAR
#define FILTER_ROAD_DIFF_MAX_ANISOTROPY 16
#define FILTER_STM_DIFF_MIN ANISOTROPIC
#define FILTER_STM_DIFF_MAG LINEAR
#define FILTER_STM_DIFF_MAX_ANISOTROPY 16
