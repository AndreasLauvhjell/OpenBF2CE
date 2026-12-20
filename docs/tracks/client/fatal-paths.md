# Windows breakpoint paths

The table records direct fatal primitives in written source with corresponding INT3 instructions in the original BF2.exe and RendDX9.dll PEs. Addresses identify traps, not padding. The corrected branches preserve MSVC debugbreak and keep abort on other platforms, except for the documented [missing-LOD retail fix](../../retail-fixes.md#collision-checks-skip-missing-lods). Existing platform behavior is recorded without changing it. A resumed breakpoint returns to the shipped continuation.

The source/entry association and exported instructions establish the inventory. Pending rows still need the branch conditions, repeated calls and continuation compared before conversion; their presence does not grant a whole-function tie. In particular, a combined source condition cannot replace independent resumable assertions.

The eight corrected trap functions were checked at their original PE branch instructions. The collision diagnostic instead skips a mesh without the requested LOD on every image; its original trap remains recorded as evidence. Socket lifetime is separately exercised by the counting API replay in `Code/Tests/socket_manager_lifetime.py`. No fatal branch was executed in a production process.

The client vehicle-entry traps at 0x4D68AA/0x4D68C9 belong to the table installed by GameClient's constructor: 0x4D28FB stores 0x8AA178, whose slot 40 points to 0x4D6820. The existing body ledger's server-symbol attribution is unchanged; this inventory checks the two ladder assertions, not a new whole-function tie.

The inventory includes the directly identified client executable and renderer sites below. The separate [unmapped candidate list](fatal-unmapped.csv) records direct fatal primitives whose original PE site was not established. Some candidates are intentional port failure paths; an abort in source alone is no evidence of a retail INT3. Neither list grants a whole-function tie.

The CommanderManager camera-invariant helper cites PE 0x45D9BB in its existing comment. Fresh instructions show RET4 at that address, followed by padding at 0x45D9BE. Its original assertion site remains unverified; that earlier source implementation is unchanged.

| Function | PE trap | Source | State |
| --- | --- | --- | --- |
| internal_debugCallback | 0x00454F38 | [Core/Debug.cpp:165](../../../Code/BF2/Core/Debug.cpp#L165) | existing Windows trap |
| Debug::~Debug | 0x00455181 | [Core/Debug.cpp:50](../../../Code/BF2/Core/Debug.cpp#L50) | existing Windows trap |
| GameServer::enterVehicle | 0x004C7941 | [Game/GameServer/GameServer.cpp:3734](../../../Code/BF2/Game/GameServer/GameServer.cpp#L3734) | pending: compare trap conditions |
| GameClient::shutdown | 0x004D3453 | [Game/GameClient/GameClient.cpp:250](../../../Code/BF2/Game/GameClient/GameClient.cpp#L250) | existing Windows trap |
| GameClient::destroyPlayer | 0x004D3A50, 0x004D3A90 | [Game/GameClient/GameClient.cpp:1564](../../../Code/BF2/Game/GameClient/GameClient.cpp#L1564) | existing Windows trap |
| GameClient::enterVehicle | 0x004D68AA, 0x004D68C9 | [Game/GameClient/GameClient.cpp:1304](../../../Code/BF2/Game/GameClient/GameClient.cpp#L1304) | existing Windows trap |
| GameLogic::reset | 0x004EEA48, 0x004EEA52 | [Game/GameLogic/GameLogic.cpp:2151](../../../Code/BF2/Game/GameLogic/GameLogic.cpp#L2151) | pending: compare trap conditions |
| Player::setDefaultVehicle | 0x004FE63D | [Game/GameLogic/Player.cpp:5130](../../../Code/BF2/Game/GameLogic/Player.cpp#L5130) | pending: compare trap conditions |
| ObjectChecker::checkStaticCollisionMeshes | 0x00536AD6 | [Game/Objects/Game/ModuleWorldObjTemplGame.cpp:1597](../../../Code/BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp#L1597) | retail fix: skip missing LOD on every image |
| Soldier::handleMessage | 0x005A75F3 | [Game/Objects/Game/Soldier.cpp:3365](../../../Code/BF2/Game/Objects/Game/Soldier.cpp#L3365) | pending: compare trap conditions |
| Soldier::handleUpdate | 0x005ABDC1 | [Game/Objects/Game/Soldier.cpp:2065](../../../Code/BF2/Game/Objects/Game/Soldier.cpp#L2065) | pending: compare trap conditions |
| Soldier::handlePlayerInput | 0x005ADFAC, 0x005AE007, 0x005AE036, 0x005AE98D, 0x005AEA04 | [Game/Objects/Game/Soldier.cpp:4036](../../../Code/BF2/Game/Objects/Game/Soldier.cpp#L4036) | pending: compare trap conditions |
| EndOfRoundInfo::setFromDataBlock | 0x005C0ED3 | [Game/EndOfRoundInfo.cpp:135](../../../Code/BF2/Game/EndOfRoundInfo.cpp#L135) | corrected Windows trap |
| MaskObjectTemplate::makeScript | 0x005F2F70 | [Game/Objects/MaskObjectTemplate.cpp:74](../../../Code/BF2/Game/Objects/MaskObjectTemplate.cpp#L74) | existing Windows trap |
| PlayerControlObject::disableCachedObject | 0x005F7BFC, 0x005F7C0D | [Game/Objects/Game/PlayerControlObject.cpp:463](../../../Code/BF2/Game/Objects/Game/PlayerControlObject.cpp#L463) | pending: compare trap conditions |
| PlayerControlObject::enter | 0x005FC9A5 | [Game/Objects/Game/PlayerControlObject.cpp:2316](../../../Code/BF2/Game/Objects/Game/PlayerControlObject.cpp#L2316) | pending: compare trap conditions |
| MaterialManager::setDefMaterial | 0x00639B7D | [Physics/MaterialManager.cpp:342](../../../Code/BF2/Physics/MaterialManager.cpp#L342) | existing Windows trap |
| MaterialManager::removeMaterial | 0x0063B572 | [Physics/MaterialManager.cpp:103](../../../Code/BF2/Physics/MaterialManager.cpp#L103) | existing Windows trap |
| MaterialManager::setAttMaterial | 0x0063BC06 | [Physics/MaterialManager.cpp:319](../../../Code/BF2/Physics/MaterialManager.cpp#L319) | existing Windows trap |
| ArmorGLComp::setSoldierIsRevived | 0x00689127 | [Game/Objects/GameLogicComp/ArmorGLComp.cpp:1987](../../../Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp#L1987) | existing Windows trap |
| CollisionMeshTemplate::load | 0x007074CD, 0x00707582 | [Physics/CollisionMeshTemplate.cpp:209](../../../Code/BF2/Physics/CollisionMeshTemplate.cpp#L209) | pending: compare trap conditions |
| IPhysicsNode::~IPhysicsNode | 0x0070A3CF | [Physics/IPhysicsNode.cpp:28](../../../Code/BF2/Physics/IPhysicsNode.cpp#L28) | corrected Windows trap |
| checkIfObjectIntersects | 0x0071B44A | [Scene/Object/Object.cpp:291](../../../Code/BF2/Scene/Object/Object.cpp#L291) | existing Windows trap |
| Object::setObjectCacheID | 0x0071D4F6 | [Scene/Object/Object.cpp:756](../../../Code/BF2/Scene/Object/Object.cpp#L756) | existing Windows trap |
| Object::updateFlags | 0x0071D692 | [Scene/Object/Object.cpp:803](../../../Code/BF2/Scene/Object/Object.cpp#L803) | existing Windows trap |
| Object::internalDestroyObject | 0x0071EB96 | [Scene/Object/Object.cpp:1784](../../../Code/BF2/Scene/Object/Object.cpp#L1784) | existing Windows trap |
| Object::getVisualBoundingRadius | 0x0071EC2F | [Scene/Object/Object.cpp:1198](../../../Code/BF2/Scene/Object/Object.cpp#L1198) | existing Windows trap |
| Object::addChild | 0x0071ED18, 0x0071ED2B | [Scene/Object/Object.cpp:1519](../../../Code/BF2/Scene/Object/Object.cpp#L1519) | existing Windows trap |
| Object::enableCachedObject | 0x0071F10A, 0x0071F1A7 | [Scene/Object/Object.cpp:707](../../../Code/BF2/Scene/Object/Object.cpp#L707) | existing Windows trap |
| Object::disableCachedObject | 0x0071FA56 | [Scene/Object/Object.cpp:657](../../../Code/BF2/Scene/Object/Object.cpp#L657) | existing Windows trap |
| Object::destroy | 0x0071FB98 | [Scene/Object/Object.cpp:769](../../../Code/BF2/Scene/Object/Object.cpp#L769) | existing Windows trap |
| Object::~Object | 0x007200EF, 0x007200F7, 0x00720100 | [Scene/Object/Object.cpp:591](../../../Code/BF2/Scene/Object/Object.cpp#L591) | existing Windows trap |
| ObjectManager::updateObjectInCuller | 0x00720F44 | [Scene/Object/ObjectManager.cpp:2962](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L2962) | corrected Windows trap |
| ObjectManager::initGrid | 0x0072134E, 0x0072135F, 0x00721370, 0x00721381, 0x00721392 | [Scene/Object/ObjectManager.cpp:625](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L625) | corrected Windows trap |
| ObjectManager::addObjectToCuller | 0x007217AB | [Scene/Object/ObjectManager.cpp:2901](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L2901) | corrected Windows trap |
| ObjectManager::createObject | 0x00723232 | [Scene/Object/ObjectManager.cpp:2751](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L2751) | corrected Windows trap |
| ObjectManager::destroyObject | 0x00724630 | [Scene/Object/ObjectManager.cpp:2324](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L2324) | corrected Windows trap |
| ObjectManager::addObjectToDestroyList | 0x007246A0, 0x007246AC, 0x007246B8 | [Scene/Object/ObjectManager.cpp:2639](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L2639) | pending: compare trap conditions |
| ObjectManager::getObjectsFromGridWithLatency | 0x00726AB4 | [Scene/Object/ObjectManager.cpp:1341](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L1341) | existing Windows trap |
| ObjectManager::deleteAllRegisteredObjects | 0x0072861B, 0x00728689, 0x007286DF, 0x00728755, 0x00728766, 0x00728777, 0x00728788 | [Scene/Object/ObjectManager.cpp:2403](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L2403) | pending: compare trap conditions |
| ObjectCache::pushObject | 0x0072894F | [Scene/Object/ObjectCache.cpp:31](../../../Code/BF2/Scene/Object/ObjectCache.cpp#L31) | corrected Windows trap |
| ObjectManager::~ObjectManager | 0x007291A8, 0x007291B5, 0x007291C2, 0x007291CF, 0x007291DC, 0x00729229, 0x0072923A, 0x0072924B, 0x0072925C, 0x0072926D | [Scene/Object/ObjectManager.cpp:3021](../../../Code/BF2/Scene/Object/ObjectManager.cpp#L3021) | pending: compare trap conditions |
| QuadTreeCuller::initQuadTree | 0x0072ABB2 | [Scene/Object/QuadTreeCuller.cpp:140](../../../Code/BF2/Scene/Object/QuadTreeCuller.cpp#L140) | pending: compare trap conditions |
| BF2HudManager::getCameraObject | 0x0074F23C | [Menu/BF2HudManager.cpp:1014](../../../Code/BF2/Menu/BF2HudManager.cpp#L1014) | existing Windows trap |
| RagDollTemplate::addParticle | 0x007E9494 | [Animation/BoneAnimation/RagDollTemplate.cpp:316](../../../Code/BF2/Animation/BoneAnimation/RagDollTemplate.cpp#L316) | pending: compare trap conditions |
| renddx9abi::Debug::~Debug | 0x10074811 | [GeomMisc/Debug.cpp:92](../../../Code/BF2/GeomMisc/Debug.cpp#L92) | existing Windows trap and subsequent null store |
| RoadCompiled::loadMesh | 0x1015B579 | [Geom/RoadCompiled.cpp:626](../../../Code/BF2/Geom/RoadCompiled.cpp#L626) | existing Windows trap |
