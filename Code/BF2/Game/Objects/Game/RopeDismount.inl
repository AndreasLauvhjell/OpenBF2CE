// [INFERRED] Private source placement. ELF 0817BAA0..0817C93B, read in full.
using namespace bf2x87;
namespace arithmetic=rope_dismount_arithmetic;
static const float radius=m_ropeTemplate->m_dismountCheckOffset;
static const float up=m_ropeTemplate->m_minYNormal;
IObject* hitObject=nullptr;
Vec3 hitPoint{0,0,0},hitNormal{0,0,0};
int hitPart;
ObjectFlagPredicator predicator(0x100u);
const Vec3 result=fallback;
for(unsigned pass=0;pass<2;++pass)
{
    Vec3 shelf=current;
    for(int height=0;height<=(pass==0?1:2);++height)
    {
        const float step=store(mul(wide(height),wide(.5f)));
        const Vec3 shelfStep{0,step,0};
        if(objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,shelf,shelfStep,&predicator,false,false,true,true,0))break;
        shelf={store(add(wide(0),wide(shelf.x))),store(add(wide(step),wide(shelf.y))),store(add(wide(0),wide(shelf.z)))};
        const Vec3 floorProbe{0,store(sub(wide(-height),wide(1))),0};
        for(int radiusIndex=0;radiusIndex<=5;++radiusIndex)
        {
            for(int index=0;index<=16;++index)
            {
                const Vec3 direction=arithmetic::direction(kGrapplingHookDirections[index],radius,radiusIndex);
                if(objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,shelf,direction,&predicator,false,false,true,true,0))continue;
                if(pass==0)
                {
                    const Vec3 floorCandidate=arithmetic::candidate(shelf,direction);
                    if(!objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,floorCandidate,floorProbe,&predicator,false,false,true,true,0) ||
                       !quietGreater(wide(hitNormal.y),wide(up)))continue;
                }
                const auto rays=arithmetic::linkDirections(shelf,direction,link.m_startParticle->m_position,link.m_endParticle->m_position);
                if(objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,link.m_startParticle->m_position,rays.start,&predicator,false,false,true,true,0))continue;
                if(objectManager->intersectLine(hitObject,hitPoint,hitNormal,hitPart,link.m_endParticle->m_position,rays.end,&predicator,false,false,true,true,0))continue;
                const Vec3 wireCandidate=arithmetic::candidate(shelf,direction);
                if(wireBoxCheckForCollision(wireCandidate,.3f,1.5f))continue;
                const Vec3 gridCandidate=arithmetic::candidate(shelf,direction);
                std::vector<IObject*> objects;
                // ELF 0817C293 / 0817C78A use primary +40. The table at
                // 088CA048 resolves to getObjectsFromGrid 08314AB0; +44 is
                // getNoCollisionObjectsFromGrid 08314AF0.
                objectManager->getObjectsFromGrid(gridCandidate,.6f,objects,&predicator);
                bool besideLadder=false;
                for(auto it=objects.begin();it!=objects.end();++it)
                {
                    if((*it)->getTemplate()->getClassID()!=CID_LadderTemplate)continue;
                    const Vec3& ladder=(*it)->getAbsolutePosition();
                    if(arithmetic::besideLadder(shelf,direction,ladder)){besideLadder=true;break;}
                }
                if(!besideLadder)return arithmetic::finish(shelf,direction,_float208);
            }
        }
    }
}
return result;
