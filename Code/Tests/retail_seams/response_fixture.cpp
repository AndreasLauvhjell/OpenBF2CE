// [TEMP] [CHOSEN, not recovered] Borrowed links are detached before engine destruction.
#include "response_fixture.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam {
ResponseReplayObject::ResponseReplayObject(const IObjectTemplate* t) : Object(t) {}
ResponseReplayObject::~ResponseReplayObject() { Object::destroy(false); }
bool ResponseReplayObject::handleCollision(IObject* other,const Vec3& speed,const Vec3& normal,
    const Vec3& distance,int ownMaterial,int otherMaterial,CollisionFaceInfo* ownFace,CollisionFaceInfo* otherFace)
{
    ++collisions; collisionOther=other; collisionSpeed=speed; collisionNormal=normal; penetration=distance;
    collisionOwnMaterial=ownMaterial; collisionOtherMaterial=otherMaterial;
    collisionOwnFace=ownFace; collisionOtherFace=otherFace;
    return false;
}
void ResponseReplayImpulse::impulseOn(const Vec3& p,const Vec3& a,const Vec3& d,float z,int m,int n)
{ ++calls; position=p; acceleration=a; direction=d; depth=z; ownMaterial=m; otherMaterial=n; }
PointResponseFixture::PointResponseFixture() : own(&ownTemplate),other(&otherTemplate)
{
    using L=object_detail::LayoutAccess;
    L::flags(&own)|=0x01000000u;
    setOtherRoot(&other,L::flags(&other)|0x01000000u);
    setPhysicsObjectLinks(own,&mesh,&ownNode);
    setPhysicsObjectLinks(other,nullptr,&otherNode);
    L::responsePhysics(&own)=&response; L::responsePhysics(&other)=&impulse;
    ownNode.setObject(&own); otherNode.setObject(&other);
    response.setObject(&own); impulse.setObject(&other);
}
PointResponseFixture::~PointResponseFixture()
{
    using L=object_detail::LayoutAccess;
    setPhysicsObjectLinks(own,nullptr,nullptr); setPhysicsObjectLinks(other,nullptr,nullptr);
    L::responsePhysics(&own)=nullptr; L::responsePhysics(&other)=nullptr;
    L::cachedRootParent(&other)=nullptr;
}
void PointResponseFixture::setOtherRoot(IObject* root,unsigned flags)
{
    using L=object_detail::LayoutAccess;
    L::flags(&other)=flags; L::cachedRootParent(&other)=root;
}
}
