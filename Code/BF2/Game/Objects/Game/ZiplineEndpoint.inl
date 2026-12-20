// [INFERRED] Private source placement. ELF 081D19E0..081D1EE4, read in full.
using namespace bf2x87;
ObjectFlagPredicator collisionPredicator(0x100u);
const Vec3 direction=zipline_endpoint_arithmetic::direction(start,coarsePoint,m_searchRadius);
ObjectFlagPredicator obstructionPredicator(0x100u);
IObject* obstructionObject=nullptr;
Vec3 obstructionPoint{0,0,0},obstructionNormal{0,0,0};
int obstructionPart;
objectManager->setOverrideLineTestLod(2);
if(objectManager->intersectLine(obstructionObject,obstructionPoint,obstructionNormal,obstructionPart,
    start,direction,&obstructionPredicator,true,false,false,true,0) && obstructionPart==666)return false;
objectManager->setOverrideLineTestLod(-1);
IObject* hitObject=nullptr;
Vec3 hitPoint{0,0,0},hitNormal{0,0,0};
int hitPart;
const bool objectHit=objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,
    start,direction,&collisionPredicator,true,false,false,true,CID_SoldierTemplate);
bool terrainHit=false;
if(objectHit && hitObject)
{
    const Real water=static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(hitPoint);
    if(quietGreater(water,wide(hitPoint.y)))return false;
    IObject* root=getRootParent(hitObject);
    if(hitObject->getTemplate()->getClassID()==CID_PlayerControlObjectTemplate ||
       hitObject->getTemplate()->getClassID()==CID_ZiplineTemplate ||
       hitObject->getTemplate()->getClassID()==CID_SupplyObjectTemplate ||
       (root && (root->getTemplate()->getClassID()==CID_PlayerControlObjectTemplate ||
                 root->getTemplate()->getClassID()==CID_ZiplineTemplate ||
                 root->getTemplate()->getClassID()==CID_SupplyObjectTemplate)))return false;
    if(hitObject->getTemplate()->getClassID()==CID_DestroyableObjectTemplate)return false;
    if(hitObject->getTemplate()->getClassID()==CID_TriggerableTargetTemplate)return false;
}
if(!objectHit)
{
    const Vec3 to=zipline_endpoint_arithmetic::endpoint(start,direction);
    float fraction;
    unsigned char material;
    terrainHit=static_cast<IHeightmapCluster*>(heightmapCluster)->intersectRayInWorldCoords(
        start,to,hitPoint,fraction,hitNormal,material,false);
    if(terrainHit)
    {
        const Real water=static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(hitPoint);
        if(quietGreater(water,wide(hitPoint.y)))terrainHit=false;
    }
}
if(objectHit || terrainHit)endpoint=hitPoint;
return objectHit || terrainHit;
