// [INFERRED] Private source placement. ELF 081CF0A0..081CFB63, read in full.
using namespace bf2x87;
static const float radius=.3f,up=1.5f;
IObject* hitObject=nullptr;
Vec3 hitPoint{0,0,0},hitNormal{0,0,0};
int hitPart;
ObjectFlagPredicator predicator(0x100u);
const Vec3 result=fallback;
for(unsigned pass=0;pass<2;++pass)
{
    Vec3 shelf=start;
    for(int shelfIndex=0;shelfIndex<=1;++shelfIndex)
    {
        const float step=store(mul(wide(shelfIndex),wide(.5f)));
        const Vec3 shelfStep{0,step,0};
        if(objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,
            shelf,shelfStep,&predicator,false,false,true,true,0))break;
        shelf={store(add(wide(0),wide(shelf.x))),store(add(wide(step),wide(shelf.y))),store(add(wide(0),wide(shelf.z)))};
        const Vec3 floorProbe{0,store(sub(wide(-shelfIndex),wide(1))),0};
        for(int radiusIndex=0;radiusIndex<=3;++radiusIndex)
        {
            for(int directionIndex=0;directionIndex<=23;++directionIndex)
            {
                Vec3 direction=zipline_motion_arithmetic::searchDirection(kZiplineSearchDirections[directionIndex],radiusIndex);
                if(objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,
                    shelf,direction,&predicator,false,false,true,true,0))continue;
                if(pass==0)
                {
                    const Vec3 candidate=zipline_motion_arithmetic::searchPosition(shelf,direction,false);
                    if(!objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,
                        candidate,floorProbe,&predicator,false,false,true,true,0) ||
                       !quietGreater(wide(hitNormal.y),wide(.5f)))continue;
                }
                const Vec3 probe=zipline_motion_arithmetic::searchPosition(shelf,direction,false);
                if(wireBoxCheckForCollision(probe,radius,up))continue;
                const Vec3 candidate=zipline_motion_arithmetic::searchPosition(shelf,direction,false);
                std::vector<IObject*> objects;
                objectManager->getObjectsFromGrid(candidate,.6f,objects,&predicator);
                bool besideLadder=false;
                for(auto it=objects.begin();it!=objects.end();++it)
                {
                    if((*it)->getTemplate()->getClassID()!=CID_LadderTemplate)continue;
                    const Vec3& ladder=(*it)->getAbsolutePosition();
                    if(zipline_motion_arithmetic::besideLadder(shelf,direction,ladder))
                    {besideLadder=true;break;}
                }
                if(!besideLadder)return zipline_motion_arithmetic::searchPosition(shelf,direction,true);
            }
        }
    }
}
return result;
