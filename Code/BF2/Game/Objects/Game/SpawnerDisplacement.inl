// [INFERRED] Private source placement. ELF 08190670..08190EBB, read in full.
using namespace bf2x87;
namespace arithmetic=spawner_displacement_arithmetic;
IPlayerControlObject* objectPco=pcoOf(object);
ObjectInterfacePredicator soldierPredicator(0x100u,IID_ISoldier);
std::vector<IObject*> soldiers;
const float radius=store(wide(object->getPhysicBoundingRadius()));
const Vec3& gridPosition=object->getAbsolutePosition();
objectManager->getObjectsFromGrid(gridPosition,radius,soldiers,&soldierPredicator);
for(int i=0;i<static_cast<int>(soldiers.size());++i)
{
    IObject* soldier=soldiers[i];
    const Vec3 initialPosition=soldier->getAbsolutePosition();(void)initialPosition;
    const Real innerRadiusValue=wide(object->getPhysicBoundingRadius());store(innerRadiusValue);
    const float innerRadius=store(mul(innerRadiusValue,wide(*g_objectSpawnerInnerCircle)));
    const Vec3& objectPosition=object->getAbsolutePosition();
    const Vec3& soldierPosition=soldier->getAbsolutePosition();
    const auto initial=arithmetic::displacement(objectPosition,soldierPosition);
    if(quietGreater(wide(innerRadius),wide(initial.distance)))
    {
        const Vec3 direction=arithmetic::horizontal(initial.delta);
        const Vec3& position=soldier->getAbsolutePosition();
        soldier->setAbsolutePosition(arithmetic::pushed(position,direction,innerRadius,initial.distance));
        if(*g_objectSpawnerDrawLines){soldier->getAbsolutePosition();++count;}
    }
    const Vec3 start=soldier->getAbsolutePosition();
    const Vec3& currentOrigin=object->getAbsolutePosition();
    const Vec3 flat=arithmetic::flatDifference(start,currentOrigin);
    const float outerRadius=object->getPhysicBoundingRadius();
    const auto step=arithmetic::step(flat,outerRadius);
    bool intersects=checkIfObjectIntersectsSoldier(object,soldier,true);
    for(int attempt=1;attempt<=*g_objectSpawnerNumTries && intersects;++attempt)
    {
        const Vec3 position=arithmetic::stepPosition(step.direction,start,step.budget,*g_objectSpawnerNumTries,attempt);
        if(*g_objectSpawnerDrawLines){soldier->getAbsolutePosition();++count;}
        soldier->setAbsolutePosition(position);
        intersects=checkIfObjectIntersectsSoldier(object,soldier,true);
    }
    const Vec3& now=soldier->getAbsolutePosition();
    bool rayHit=false;
    if(!arithmetic::unmoved(start,now))
    {
        const Vec3 latestSoldier=soldier->getAbsolutePosition();
        const Vec3 latestObject=object->getAbsolutePosition();
        rayHit=checkIfRayHitAnyObject(latestObject,latestSoldier,object,true)!=0;
    }
    if(objectPco && (intersects || rayHit))
    {
        IPlayerControlObject* soldierPco=pcoOf(soldier);
        // ELF 08190C7B: the soldier PCO dereference is unchecked as shipped.
        IPlayer* occupant=soldierPco->getOccupingPlayer();
        IObject* vehicle=occupant?occupant->getVehicle():nullptr;
        if(!occupant || vehicle==occupant->getVehicle())
        {
            Vec3 exit{0,0,0};
            if(objectPco->isAllowedToExit())objectPco->getAltExitPosition(exit);
            else objectPco->getExitPosition(exit);
            soldier->setAbsolutePosition(exit);
        }
    }
    if(IPhysicsNode* node=static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(soldier)))node->reset(true);
}
