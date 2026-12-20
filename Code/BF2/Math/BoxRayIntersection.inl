// [INFERRED] Fragment of LocalBoundingBox.cpp. Engine ELF 083B32A0..083B3CD4;
// libaidll 00496AC0..0049754E has the same arithmetic and selection boundaries.
    using namespace bf2x87;
    const auto product=[](Real ax,Real ay,Real az,Real bx,Real by,Real bz) {
        return add(add(mul(ay,by),mul(ax,bx)),mul(az,bz));
    };
    const auto transformLane=[&](const Vec3& p,int lane,bool minimum) {
        const Real x=mul(wide(transform.m[lane]),wide(p.x));
        const Real y=mul(wide(transform.m[4+lane]),wide(p.y));
        const Real z=mul(wide(transform.m[8+lane]),wide(p.z));
        if (minimum && lane==1) {
            const float first=store(x),sum=store(add(y,wide(first)));
            const Real xyz=add(z,wide(sum)); store(xyz);
            return wide(store(add(xyz,wide(transform.m[12+lane]))));
        }
        Real sum=minimum ? add(x,y) : add(y,x);
        sum=add(sum,z);
        return add(sum,wide(transform.m[12+lane]));
    };
    const Real minX=transformLane(m_min,0,true);
    const float minY=store(transformLane(m_min,1,true)),minZ=store(transformLane(m_min,2,true));
    store(minX);
    const Real maxX=transformLane(m_max,0,false),maxY=transformLane(m_max,1,false),maxZ=transformLane(m_max,2,false);
    store(maxX); store(maxY); store(maxZ);
    Plane3 planes[6]{};
    for (int pair=0;pair<3;++pair) {
        const int axis=8-pair*4;
        const Vec3 n{transform.m[axis],transform.m[axis+1],transform.m[axis+2]};
        planes[pair*2].normal=n;
        planes[pair*2].d=store(-product(wide(n.x),wide(n.y),wide(n.z),maxX,maxY,maxZ));
        planes[pair*2+1].normal={-n.x,-n.y,-n.z};
        planes[pair*2+1].d=store(-product(-wide(n.x),-wide(n.y),-wide(n.z),minX,wide(minY),wide(minZ)));
    }
    const auto distance=[&](const Vec3& p) {
        const Real x=sub(wide(p.x),wide(ray.origin.x)),y=sub(wide(p.y),wide(ray.origin.y)),z=sub(wide(p.z),wide(ray.origin.z));
        store(x); store(y); store(z);
        const Real square=add(add(mul(x,x),mul(y,y)),mul(z,z));
        const Real answer=squareRoot(square);
        return isNaN(answer) ? wide(sqrtf(store(square))) : answer; // ELF SQRTF 083B3C6B / 083B3C2E / 004974DB / 0049749E
    };
    const auto along=[&](const Vec3& p) {
        return product(sub(wide(p.x),wide(ray.origin.x)),sub(wide(p.y),wide(ray.origin.y)),
            sub(wide(p.z),wide(ray.origin.z)),wide(ray.direction.x),wide(ray.direction.y),wide(ray.direction.z));
    };
    const auto side=[&](const Plane3& p,bool spilled) {
        if (spilled) {
            const float first=store(mul(wide(ray.origin.x),wide(p.normal.x)));
            const float sum=store(add(wide(first),mul(wide(ray.origin.y),wide(p.normal.y))));
            const Real xyz=add(mul(wide(ray.origin.z),wide(p.normal.z)),wide(sum)); store(xyz);
            return wide(store(add(xyz,wide(p.d))));
        }
        return add(product(wide(p.normal.x),wide(p.normal.y),wide(p.normal.z),
            wide(ray.origin.x),wide(ray.origin.y),wide(ray.origin.z)),wide(p.d));
    };
    float entry=-FLT_MAX,exit=FLT_MAX;
    Vec3 entryPoint{};
    int entryPlane=-1;
    for (int i=0;i<6;i+=2) {
        Vec3 positive{},negative{};
        if (!findIntersection(planes[i],ray,positive)) {
            if (greaterEqual(side(planes[i],false),wide(0)) || greaterEqual(side(planes[i+1],false),wide(0))) return false;
            continue;
        }
        const float positiveDistance=store(distance(positive));
        if (!findIntersection(planes[i+1],ray,negative)) continue;
        const Real negativeDistance=distance(negative);
        const float savedNegative=store(negativeDistance);
        const bool positiveBehind=greater(wide(0),along(positive)),negativeBehind=greater(wide(0),along(negative));
        if (positiveBehind && negativeBehind) return false;
        const Vec3& n=planes[i].normal;
        const Real orientation=product(wide(n.x),wide(n.y),wide(n.z),wide(ray.direction.x),wide(ray.direction.y),wide(ray.direction.z));
        if (greater(wide(0),orientation)) {
            if (greaterEqual(negativeDistance,wide(positiveDistance))) {
                if (greater(wide(positiveDistance),wide(entry)) && !positiveBehind) {
                    entry=positiveDistance; entryPoint=positive; entryPlane=i;
                }
                if (greater(wide(exit),wide(savedNegative)) && !negativeBehind) exit=savedNegative;
                continue;
            }
            if (!less(side(planes[i],false),wide(0))) return false;
        } else {
            if (greaterEqual(wide(positiveDistance),negativeDistance)) {
                if (greater(negativeDistance,wide(entry)) && !negativeBehind) {
                    entry=store(negativeDistance); entryPoint=negative; entryPlane=i+1;
                }
                if (greater(wide(exit),wide(positiveDistance)) && !positiveBehind) exit=positiveDistance;
                continue;
            }
            if (!less(side(planes[i+1],true),wide(0))) return false;
        }
    }
    if (!greater(wide(entry),wide(-FLT_MAX)) || !greater(wide(exit),wide(entry))) return false;
    position=entryPoint;
    if (normal) *normal=planes[entryPlane].normal;
    return true;
