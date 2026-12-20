// [INFERRED] Arithmetic fragment of ResponsePhysics.cpp, not a separate retail TU.
// ELF 0x08369E50..0x0836B042. Included inside the native dedicated method.
    using namespace response_arithmetic;
    typedef object_detail::LayoutAccess L;

    if (!m_enabled)
        return;
    if ((getCollisionGroups() & 1) != 0)                                  // +0x54
        return;
    if (!hasCollisionLod(1))                                              // +0x74
        return;

    IObject* const object = m_object;
    const auto cluster=[]() { return static_cast<IHeightmapCluster*>(heightmapCluster); };

    // 1. the two submarines
    const IObjectTemplate* const objectTemplate = L::objectTemplate(object);   // +0x14
    if (compareIgnoreCase(objectTemplate->getName().c_str(), "xpak_seascooter") == 0 ||
        compareIgnoreCase(L::objectTemplate(m_object)->getName().c_str(), "ve_sdv") == 0)
    {
        Vec3 p = m_object->getAbsolutePosition();                         // slot 27
        const float water = cluster()->getWaterLevelInWorldCoords(p.x, p.z);   // slot 38
        if (p.y > water)
        {
            p.y = water;
            m_object->setAbsolutePosition(p);                             // slot 28
        }
    }

    // 2. never below the terrain
    Vec3 normal;
    normal.x = normal.y = normal.z = 0.0f;
    Vec3 adjustMean;
    adjustMean.x = adjustMean.y = adjustMean.z = 0.0f;
    const Vec3& position = object->getAbsolutePosition();
    {
        // ELF 08369F9A..08369FAE: compare Y minus the unspilled return.
        const Real terrain = cluster()->getHeightInWorldCoords(position);  // slot 28
        if (greater(wide(0),sub(wide(position.y),wide(terrain))))
        {
            Vec3 lifted;
            lifted.x = position.x;
            lifted.y = store(terrain); // ELF 0836B008
            lifted.z = position.z;
            object->setAbsolutePosition(lifted);
        }
    }

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));   // +0x44
    IPhysicsNode* const rootNode = node->getRootNode();                   // +0x150
    float lowestY = 3.4028235e38f;
    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(L::collisionMesh(object));   // +0x40
    const int vertexCount = mesh->getVertexCount(1);                      // slot 16
    if (!vertexCount)
        return;
    ++collisionStatsData->unknown04;                                      // +0x04
    bool testVertices = true;

    // 4. the prefilter
    if (vertexCount > 10)
    {
        const LocalBoundingBox* const box =
            static_cast<const LocalBoundingBox*>(mesh->getBoundingBox(1));   // slot 22
        float extent = fabsf(box->m_max.x);
        if (!lessEqual(wide(fabsf(box->m_min.x)),wide(extent)))
            extent = fabsf(box->m_min.x);
        float ey = fabsf(box->m_min.y);
        if (!greater(wide(ey),wide(fabsf(box->m_max.y))))
            ey = fabsf(box->m_max.y);
        if (!greater(wide(extent),wide(ey)))
            extent = ey;
        const float reach=store(mul(wide(extent),wide(1.4299999f)));

        const Mat4& t1 = L::parent(object) ? object->getRelativeTransformation()   // slot 58
                                           : object->getAbsoluteTransformation(); // slot 33
        Vec3 front;
        front=stored(plus(times({wide(t1.m[8]),wide(t1.m[9]),wide(t1.m[10])},wide(box->m_max.z)),load(position)));
        const Mat4& t2 = L::parent(object) ? object->getRelativeTransformation()
                                           : object->getAbsoluteTransformation();
        Vec3 back;
        back=stored(plus(times({wide(t2.m[8]),wide(t2.m[9]),wide(t2.m[10])},wide(box->m_min.z)),load(position)));
        unsigned char material = 0;
        const float frontReach=store(sub(wide(front.y),wide(reach)));
        if (greater(sub(wide(frontReach),wide(cluster()->getHeightAndNormalInWorldCoords(front.x,front.z,normal,material))),wide(0)))
        {
            const float backReach=store(sub(wide(back.y),wide(reach)));
            if (greater(sub(wide(backReach),wide(cluster()->getHeightAndNormalInWorldCoords(back.x,back.z,normal,material))),wide(0)))
                testVertices = false;
        }
    }

    bool intersecting = false;
    if (!s_springTransformInitialised)
    {
        s_springTransform = Mat4::getIdentity();
        s_springTransformInitialised = true;
    }

    // 5. the transform
    const float* m;
    if (L::objectTemplate(object)->getClassID() == CID_SpringTemplate)  // +0x10
    {
        const Mat4& rootTransform = getRootParent(object)->getAbsoluteTransformation();
        s_springTransform.m[0]  = rootTransform.m[0];
        s_springTransform.m[1]  = rootTransform.m[1];
        s_springTransform.m[2]  = rootTransform.m[2];
        s_springTransform.m[4]  = rootTransform.m[4];
        s_springTransform.m[5]  = rootTransform.m[5];
        s_springTransform.m[6]  = rootTransform.m[6];
        s_springTransform.m[8]  = rootTransform.m[8];
        s_springTransform.m[9]  = rootTransform.m[9];
        s_springTransform.m[10] = rootTransform.m[10];
        s_springTransform.m[12] = position.x;
        s_springTransform.m[13] = position.y;
        s_springTransform.m[14] = position.z;
        m = s_springTransform.m;
    }
    else
    {
        m = object->getAbsoluteTransformation().m;
    }

    // 6. the vertices
    int material = 0;
    int contactCount = 0;
    for (int i = 0; i < vertexCount; ++i)
    {
        const float* vertices=static_cast<const float*>(mesh->getVertexVector(1));
        const float* const v = vertices + i * 3;
        const auto lane=[&](int n) { return store(add(add(add(mul(wide(m[4+n]),wide(v[1])),
            mul(wide(m[n]),wide(v[0]))),mul(wide(m[8+n]),wide(v[2]))),wide((&position.x)[n]))); };
        const Vec3 world{lane(0),lane(1),lane(2)};

        if (testVertices)
        {
            bool handled = false;
            material = mesh->getMaterialForVertex(1, i) & 0xFFFF;         // slot 18, a u16
            unsigned char surfaceMaterial = 0;
            // ELF 0836A990..0836A9B9: retain height through the depth subtraction.
            Real surface = cluster()->getHeightAndNormalInWorldCoords(world.x, world.z, normal,
                                                                     surfaceMaterial);
            if (material == 7000)
            {
                const float water = cluster()->getWaterLevelInWorldCoords(world.x, world.z);
                if (water > surface)
                {
                    surface = water;
                    surfaceMaterial = 1;
                }
            }
            const Real liveDepth=sub(wide(world.y),wide(surface));
            const float depth=store(liveDepth);
            if (!greater(liveDepth,wide(0)) && (vertexCount>3 || -depth>m_positionalAdjusts.y))
            {
                intersecting = true;
                Vec3 point;
                point.x = world.x;
                point.y = store(surface); // ELF 0836AA1D
                point.z = world.z;
                Vec3 relative;
                relative.x = world.x - position.x;
                relative.y = store(sub(surface, wide(position.y))); // ELF 0836AA4D
                relative.z = world.z - position.z;

                Vec3 speed = rootNode->getTangentSpeed(point);            // +0xA4
                const float speedSq=store(squaredXYZ(load(speed)));
                if (speedSq > node->getHandleCollisionSpeed())           // +0x158
                {
                    handled = true;
                    object->handleCollision(0, speed, normal, relative, material,
                                            surfaceMaterial, 0, 0);     // slot 45
                }
                rootNode->setIsInAir(false);                              // +0x1AC
                if (!handled)
                    material = mesh->getMaterialForVertex(1, i) & 0xFFFF;
                const float speedSq2=store(squaredXYZ(load(speed)));
                const float hcs = node->getHandleCollisionSpeed();
                if (greaterEqual(wide(speedSq2),mul(wide(hcs),wide(hcs))))
                    addEffect(material, surfaceMaterial, speed, speedSq2, point, normal);
                impulseOn(relative, speed, normal, depth, material, surfaceMaterial);   // +0x30
                addAdjustVector(&adjustMean, &point, contactCount);
                ++contactCount;
            }
        }
        if (lowestY > world.y)
            lowestY = world.y;
    }

    // 7. the water
    const float water = cluster()->getWaterLevelInWorldCoords(position.x, position.z);
    const float lowestAboveWater=store(sub(wide(lowestY),wide(water)));
    const float floaterMod = rootNode->getFloaterMod();                   // +0x168
    if (!less(wide(lowestAboveWater),wide(0)) || material == 7000)
    {
        node->setUnderWater(0.0f);                                        // +0x108
    }
    else
    {
        if (0.0f >= node->getUnderWater())                                // +0x10C - entering
        {
            const int firstMaterial = mesh->getMaterialForVertex(1, 0) & 0xFFFF;
            Vec3 penetration;
            penetration.x = 0.0f;
            penetration.y = water - position.y;
            penetration.z = 0.0f;
            Vec3 up;
            up.x = 0.0f;
            up.y = 1.0f;
            up.z = 0.0f;
            object->handleCollision(0, rootNode->getPositionalSpeed(), up, penetration,
                                    firstMaterial, 1, 0, 0);
        }
        float depth = -lowestAboveWater;
        if (!(depth < 1.0f))
            depth = 1.0f;
        node->setUnderWater(depth);
        node->setIsInAir(false);

        if (node == rootNode && fabsf(floaterMod - 0.0f) > FLT_EPSILON)
        {
            const LocalBoundingBox* const box =
                static_cast<const LocalBoundingBox*>(mesh->getBoundingBox(1));
            const float sizeX = box->m_max.x - box->m_min.x;
            const float sizeY = box->m_max.y - box->m_min.y;
            const float sizeZ = box->m_max.z - box->m_min.z;
            const float upX = fabsf(m[1]);
            const float upY = fabsf(m[5]);
            const float upZ = fabsf(m[9]);
            const Mat4& inv = m_object->getInvAbsoluteTransformation();   // slot 34
            const Vec3 localUp=stored(rotate(inv,{0,1,0}));
            const float lx=localUp.x,ly=localUp.y,lz=localUp.z;
            const float aboveWater=store(sub(wide(position.y),wide(water)));
            const float gravity = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity();   // +0x20
            const Real g=mul(wide(node->getGravityModifier()),wide(gravity));

            float total = 0.0f;
            float maxWeight = 0.0f;
            Vec3 mean;
            mean.x = mean.y = mean.z = 0.0f;
            for (int corner = 0; corner <= 7; ++corner)
            {
                Vec3 c;
                c.x = (corner & 4) ? box->m_max.x : box->m_min.x;
                c.y = (corner & 2) ? box->m_max.y : box->m_min.y;
                c.z = (corner & 1) ? box->m_max.z : box->m_min.z;
                const Real h=add(add(add(mul(wide(c.x),wide(lx)),mul(wide(c.y),wide(ly))),
                    mul(wide(lz),wide(c.z))),wide(aboveWater));
                if (greater(h,wide(0)))
                    continue;
                const Real d=-h;
                const auto capped=[&](float size) { const Real q=div(d,wide(size)); return less(q,wide(1)) ? q : wide(1); };
                const Real w=add(mul(capped(sizeZ),wide(upZ)),add(mul(capped(sizeY),wide(upY)),mul(capped(sizeX),wide(upX))));
                if (!greater(wide(maxWeight),w)) maxWeight=store(w);
                total=store(add(wide(total),w));
                mean=stored(plus(times(load(c),w),load(mean)));
            }
            if (total > 0.0099999998f)
            {
                const Real inv2=div(wide(1),wide(total));
                const Real cx=mul(wide(mean.x),inv2),cy=mul(wide(mean.y),inv2),cz=mul(inv2,wide(mean.z));
                Vec3 at;
                const auto lane=[&](int n) { return store(add(add(mul(wide(m[n]),cx),mul(wide(m[4+n]),cy)),mul(wide(m[8+n]),cz))); };
                at={lane(0),lane(1),lane(2)};
                Vec3 accel;
                accel.x = 0.0f;
                accel.y=store(mul(-g,mul(wide(maxWeight),wide(floaterMod))));
                accel.z = 0.0f;
                node->addAccelerationAtRelativePosition(at, accel);       // +0x94
            }
        }
    }

    // 8.
    m_isIntersectingTerrain = intersecting;
    m_intersectingTerrainPoint = adjustMean;
