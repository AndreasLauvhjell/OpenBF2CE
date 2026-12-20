// [INFERRED] Arithmetic fragment of ResponsePhysics.cpp, not a separate retail TU.
// ELF 0x083668B0..0x08369E43. Included inside the native dedicated method.
    using namespace response_arithmetic;
    typedef object_detail::LayoutAccess L;

    if (!m_enabled)
        return;

    IResponsePhysics* const response =
        static_cast<IResponsePhysics*>(L::responsePhysics(object));
    IResponsePhysics* const otherResponse =
        static_cast<IResponsePhysics*>(L::responsePhysics(other));
    if (otherResponse->getClassID() != CID_ResponsePhysics
        && otherResponse->getClassID() != CID_StaticResponsePhysics)
        return;
    if (!object->hasCollisionLod(1))
        return;

    IPhysicsNode* const rootNode =
        static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(object)));
    IPhysicsNode* const otherRootNode =
        static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(other)));
    IPhysicsNode* const otherNode = static_cast<IPhysicsNode*>(L::physicsNode(other));

    int otherLod = rootNode->getOtherCollisionLod();
    if (otherLod < 0)
        otherLod = 1;
    if (otherLod == 0 && (otherRootNode->getIsMobile() == true || otherNode->getIsMobile() == true))
        otherLod = 2;
    if (!other->hasCollisionLod(otherLod))
        return;

    const Mat4& otherTransform = other->getAbsoluteTransformation();
    const Mat4& otherInverse = other->getInvAbsoluteTransformation();

    if (!s_objectSpringTransformInitialised)
    {
        s_objectSpringTransform = Mat4::getIdentity();
        s_objectSpringTransformInitialised = true;
    }

    const unsigned int objectTemplateCid = object->getTemplate()->getClassID();
    const Mat4* objectTransform;
    if (objectTemplateCid == CID_SpringTemplate)
    {
        const Mat4& rootTransform = getRootParent(object)->getAbsoluteTransformation();
        s_objectSpringTransform.m[0] = rootTransform.m[0];
        s_objectSpringTransform.m[1] = rootTransform.m[1];
        s_objectSpringTransform.m[2] = rootTransform.m[2];
        s_objectSpringTransform.m[4] = rootTransform.m[4];
        s_objectSpringTransform.m[5] = rootTransform.m[5];
        s_objectSpringTransform.m[6] = rootTransform.m[6];
        s_objectSpringTransform.m[8] = rootTransform.m[8];
        s_objectSpringTransform.m[9] = rootTransform.m[9];
        s_objectSpringTransform.m[10] = rootTransform.m[10];
        const Vec3& position = object->getAbsolutePosition();
        s_objectSpringTransform.m[12] = position.x;
        s_objectSpringTransform.m[13] = position.y;
        s_objectSpringTransform.m[14] = position.z;
        objectTransform = &s_objectSpringTransform;
    }
    else
    {
        objectTransform = &object->getAbsoluteTransformation();
    }

    const bool responseIsStatic = response->getClassID() == CID_StaticResponsePhysics;
    const Vec3& rootVelocity = rootNode->getLinearIntegrationVelocity();
    const Vec3& otherRootVelocity = otherRootNode->getLinearIntegrationVelocity();
    Vec3 motion;
    motion=stored(times(difference(rootVelocity,otherRootVelocity),wide(dt)));

    const Vector rotatedCollisionOffset =
        rotate(*objectTransform, rootNode->getCenterOfCollisionOffset());
    motion=stored(minus(load(motion),rotatedCollisionOffset));
    if (!responseIsStatic)
    {
        const Vec3& objectPosition = object->getAbsolutePosition();
        const Vec3& rootPosition = rootNode->getAbsolutePosition();
        motion=stored(plus(difference(objectPosition,rootPosition),load(motion)));
    }

    const Vec3& objectPosition = object->getAbsolutePosition();
    Vec3 previousPosition;
    previousPosition=stored(difference(objectPosition,motion));

    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(L::collisionMesh(object));
    unsigned int vertexCount = mesh->getVertexCount(1);
    if (!vertexCount)
        return;
    if (s_collectMeshVertexStats == 1)
    {
        ++s_meshQueryCount;
        s_meshVertexQueries += vertexCount;
    }

    IPhysicsNode* const objectNode = static_cast<IPhysicsNode*>(L::physicsNode(object));
    ICollisionMesh* const otherMesh = static_cast<ICollisionMesh*>(L::collisionMesh(other));
    Vec3 normal;
    normal.x = normal.y = normal.z = 0.0f;
    Vec3 hitPosition;
    hitPosition.x = hitPosition.y = hitPosition.z = 0.0f;
    float planeDistance;
    float alongDistance;
    int otherMaterial = 0;
    unsigned int faceInfoStorage[4];
    faceInfoStorage[0] = 0;                         // the other three dwords are not initialised
    CollisionFaceInfo* const faceInfo =
        reinterpret_cast<CollisionFaceInfo*>(faceInfoStorage);

    // The retail tiny-object correction occurs before the frame collision counter and changes
    // both this test's relative motion and the object's absolute position.
    if (objectNode->getIsMobile()
        && mesh->getBoundingRadius(1) < 0.30000001f
        && otherMesh->getDistance(otherLod, false, otherTransform, otherInverse,
                                  previousPosition, motion, normal, hitPosition,
                                  planeDistance, alongDistance, &otherMaterial, faceInfo,
                                  true, false))
    {
        Vec3 correctionDirection = motion;
        normalize(correctionDirection);
        const Vector correction=times(load(correctionDirection),-wide(alongDistance));
        motion=stored(minus(load(motion),correction));
        const Vec3 savedCorrection=stored(correction);
        object->setAbsolutePosition(stored(difference(object->getAbsolutePosition(),savedCorrection)));
    }

    ++collisionStatsData->unknown00;
    const bool otherResponseIsStatic =
        otherResponse->getClassID() == CID_StaticResponsePhysics;
    bool isParticle = false;
    if (objectTemplateCid == CID_ParticleTemplate
        || other->getTemplate()->getClassID() == CID_ParticleTemplate)
        isParticle = true;

    IResponsePhysics* const rootResponse = response->getRootResponse();
    IResponsePhysics* const otherRootResponse = otherResponse->getRootResponse();
    const unsigned int rootResponseCid = rootResponse->getClassID();
    const unsigned int otherRootResponseCid = otherRootResponse->getClassID();

    bool playerControlAgainstStatic = false;
    if (otherRootResponseCid == CID_StaticResponsePhysics && objectNode == rootNode)
    {
        IObject* const rootObject = getRootParent(object);
        playerControlAgainstStatic =
            rootObject->queryInterface(IID_IPlayerControlObject) != 0;
    }

    if (playerControlAgainstStatic && gameLogic->isServer() == true
        && getShouldTestDeathMaterial())
    {
        const Mat4& previousTransform = objectNode->getPrevTransformation();
        Vec3 start;
        start.x = previousTransform.m[12];
        start.y = previousTransform.m[13];
        start.z = previousTransform.m[14];
        Vec3 direction = collisionSubtract(object->getAbsolutePosition(), start);
        if (otherMesh->getDistance(otherLod, false, otherTransform, otherInverse,
                                   start, direction, normal, hitPosition,
                                   planeDistance, alongDistance, &otherMaterial, faceInfo,
                                   true, false) == true)
        {
            if (otherResponse->getClassID() != CID_StaticResponsePhysics
                && otherRootNode->getMass() > rootNode->getMass())
                collisionAssignWeak(m_sharedF4, other);

            const Vec3& zeroPosition = Vec3::getZero();
            const Vec3& zeroSpeed = Vec3::getZero();
            object->handleCollision(other, zeroSpeed, normal, zeroPosition,
                                    666, 666, 0, 0);
            return;
        }
    }

    bool wholeObjectRay = false;
    if (responseIsStatic && static_cast<int>(vertexCount) <= s_smallStaticVertexLimit
        && !mesh->hasLod(4))
    {
        const float objectRadius = mesh->getBoundingRadius(1);
        if (greater(mul(wide(otherMesh->getBoundingRadius(otherLod)),wide(0.5f)),wide(objectRadius)))
        {
            wholeObjectRay = true;
            if (objectTemplateCid == CID_LadderTemplate)
                return;
        }
    }

    // The original is a guarded function-local vector at 0x8ABAAA0. Pass 0 fills rotation-only
    // vertices, pass 1 indexes the same storage with the mesh's u16 edge pairs.
    static std::vector<Vec3> transformedVertices;
    transformedVertices.clear();

    unsigned short syntheticFace[4] = { 0, 1, 2, 1 };
    Vec3 syntheticVertices[3];
    for (int i = 0; i != 3; ++i)
        syntheticVertices[i].x = syntheticVertices[i].y = syntheticVertices[i].z = 0.0f;

    const int firstMode = treePassOnly ? 2 : 0;
    for (int mode = firstMode; mode <= 2; ++mode)
    {
        const unsigned short* indexData = 0;
        const unsigned short* faceData = 0;
        const Vec3* vertices = 0;
        int iterationCount = 0;
        float treeRadius = 0.0f;
        Vec3 otherCollisionCentre;
        otherCollisionCentre.x = otherCollisionCentre.y = otherCollisionCentre.z = 0.0f;

        if (mode == 1)
        {
            if (!playerControlAgainstStatic || !s_enableEdgePushPass)
                continue;
            indexData = static_cast<const unsigned short*>(mesh->getEdgeIndexVector(1));
            iterationCount = mesh->getEdgeIndexVectorSize(1) / 2;
            faceData = static_cast<const unsigned short*>(mesh->getFaceVector(1));
            vertices = static_cast<const Vec3*>(mesh->getVertexVector(1));
            (void)faceData;
            (void)vertices;
        }
        else if (mode == 2)
        {
            if (otherNode != otherRootNode)
                continue;
            treeRadius = objectNode->getTreeCollisionRadius();
            if (!object->hasCollisionLod(4) && !greater(wide(treeRadius),wide(0)))
                continue;
            if (object->hasCollisionLod(4))
            {
                if (treeRadius < 0.0099999998f)
                    treeRadius = 0.30000001f;
                iterationCount = mesh->getFaceCount(4);
                faceData = static_cast<const unsigned short*>(mesh->getFaceVector(4));
                vertices = static_cast<const Vec3*>(mesh->getVertexVector(4));
            }
            else
            {
                if (!object->hasCollisionLod(1))
                    continue;
                iterationCount = 1;
                faceData = syntheticFace;
                const LocalBoundingBox* const box =
                    static_cast<const LocalBoundingBox*>(mesh->getBoundingBox(1));
                const Real centreX=mul(add(wide(box->m_max.x),wide(box->m_min.x)),wide(0.5f));
                syntheticVertices[0].x = store(centreX);
                syntheticVertices[0].y = box->m_min.y;
                syntheticVertices[0].z = 0.0f;
                syntheticVertices[1].x = store(centreX);
                syntheticVertices[1].y = box->m_max.y;
                syntheticVertices[1].z = 0.0f;
                syntheticVertices[2].x = store(add(centreX,wide(0.050000001f)));
                syntheticVertices[2].y = box->m_min.y;
                syntheticVertices[2].z = 0.0f;
                vertices = syntheticVertices;
            }
            otherCollisionCentre = stored(transform(
                otherTransform, otherRootNode->getCenterOfCollisionOffset()));
        }
        else
        {
            iterationCount = static_cast<int>(vertexCount);
        }

        for (int iteration = 0; iteration < iterationCount; ++iteration)
        {
            Vec3 rayStart;
            rayStart.x = rayStart.y = rayStart.z = 0.0f;
            Vec3 rayDirection;
            rayDirection.x = rayDirection.y = rayDirection.z = 0.0f;
            Vec3 rotatedVertex;
            rotatedVertex.x = rotatedVertex.y = rotatedVertex.z = 0.0f;
            Vec3 treeContactPoint;
            treeContactPoint.x = treeContactPoint.y = treeContactPoint.z = 0.0f;
            float separatingFloor = 0.0f;
            const Vec3* edgeFirst=nullptr;
            const Vec3* edgeSecond=nullptr;

            if (mode == 2)
            {
                const unsigned short* const face = faceData + 4 * iteration;
                const Vector firstLive=firstTreeVertex(*objectTransform,vertices[face[0]]);
                const Vec3 first=stored(firstLive);
                Vector secondLive=transform(*objectTransform,vertices[face[1]]);
                Vec3 second=stored(secondLive);
                const Vec3 planeAxis = collisionRow(otherTransform, 1);
                const Real firstSide=dot(minus(firstLive,load(otherCollisionCentre)),load(planeAxis));
                Real secondSide=dot(minus(secondLive,load(otherCollisionCentre)),load(planeAxis));
                if (less(secondSide,wide(0))==less(firstSide,wide(0)))
                {
                    secondLive=transform(*objectTransform,vertices[face[2]]);
                    second=stored(secondLive);
                    secondSide=dot(minus(secondLive,load(otherCollisionCentre)),load(planeAxis));
                }
                if (less(firstSide,wide(0))==less(secondSide,wide(0)))
                    continue;

                const Real fraction=div(secondSide,sub(secondSide,firstSide));
                const Vector contact=plus(load(second),times(difference(first,second),fraction));
                treeContactPoint=stored(contact);
                const Vector start=minus(contact,load(motion));
                rayStart=stored(start);
                rotatedVertex=stored(minus(load(otherCollisionCentre),start));
                // ELF 0836928B..083692D7 -> 08368AD0 -> 083670D9 stores this
                // same centre-minus-start vector for the optional debug line.
                rayDirection=rotatedVertex;
            }
            else if (mode == 1)
            {
                const unsigned short firstIndex=indexData[2*iteration];
                const unsigned short secondIndex=indexData[2*iteration+1];
                edgeFirst=&transformedVertices[firstIndex];
                edgeSecond=&transformedVertices[secondIndex];
                mesh->getMaterialForVertex(1,firstIndex);
            }
            else
            {
                const Vec3* const sourceVertices =
                    static_cast<const Vec3*>(mesh->getVertexVector(1));
                rotatedVertex = stored(rotate(*objectTransform, sourceVertices[iteration]));
                transformedVertices.push_back(rotatedVertex);
            }

            if (mode != 2)
            {
                if (wholeObjectRay)
                {
                    rayStart = previousPosition;
                    rayDirection = collisionAdd(motion, rotatedVertex);
                }
                else if (iterationCount <= 3)
                {
                    const Vec3* const sourceVertices =
                        static_cast<const Vec3*>(mesh->getVertexVector(1));
                    const float halfHeight = fabsf(sourceVertices[0].y);
                    const Vec3 localUp = collisionRow(*objectTransform, 1);
                    rotatedVertex=stored(times(load(localUp),mul(wide(halfHeight),wide(-2))));
                    const Vector origin=translation(*objectTransform);
                    Vector start;
                    if (iteration == 0)
                    {
                        start=plus(origin,times(load(localUp),wide(halfHeight)));
                    }
                    else
                    {
                        start=plus(origin,times(load(localUp),add(wide(halfHeight),wide(0.1f))));
                        const Vec3 localForward = collisionRow(*objectTransform, 2);
                        if (iteration == 1)
                            start=plus(start,times(load(localForward),wide(0.1f)));
                        else
                            start=minus(start,times(load(localForward),wide(0.1f)));
                    }
                    rayStart=stored(start);

                    const Mat4& nodeTransform = rootNode->getAbsoluteTransformation();
                    const Vector offset=minus(translation(*objectTransform),load(rootNode->getAbsolutePosition()));
                    const Vec3 nodeRight = collisionRow(nodeTransform, 0);
                    const Real side=dot(offset,load(nodeRight));
                    const Vector halfRight=times(load(nodeRight),wide(0.5f));
                    if (!less(side,wide(0.5f)))
                    {
                        rayStart=stored(minus(load(rayStart),halfRight));
                        rotatedVertex=stored(plus(load(rotatedVertex),halfRight));
                    }
                    else if (!greater(side,wide(-0.5f)))
                    {
                        rayStart=stored(plus(load(rayStart),halfRight));
                        rotatedVertex=stored(minus(load(rotatedVertex),halfRight));
                    }
                    motion.x = motion.y = motion.z = 0.0f;
                    // ELF 0x8368CDE -> 0x83670B4/0x83670C1 and PE 0x69C3B3..0x69C405
                    // clear motion only. A non-static response still adds the wheel span;
                    // clearing the final ray loses tyre contact/friction on carrier decks.
                    rayDirection = responseIsStatic ? motion : collisionAdd(motion, rotatedVertex);
                }
                else if (responseIsStatic)
                {
                    rayStart = collisionAdd(rotatedVertex, previousPosition);
                    rayDirection = motion;
                }
                else
                {
                    rayStart = previousPosition;
                    rayDirection = collisionAdd(motion, rotatedVertex);
                }
            }

            if (s_drawObjectCollisionLines)
            {
                const Vec3 rayEnd = collisionAdd(rayStart, rayDirection);
                collisionManager->drawLine(rayStart, rayEnd, 0xFF00FF00u);
            }

            if (mode == 1)
            {
                const Vec3* const first=edgeFirst;
                const Vec3* const second=edgeSecond;

                const Vector firstLive=plus(load(*first),translation(*objectTransform));
                const Vector secondLive=plus(load(*second),translation(*objectTransform));
                const Vec3 firstPoint=stored(firstLive),secondPoint=stored(secondLive);
                const Vec3 edge=stored(minus(secondLive,firstLive));

                Vec3 firstNormal;
                firstNormal.x = firstNormal.y = firstNormal.z = 0.0f;
                Vec3 firstHit;
                firstHit.x = firstHit.y = firstHit.z = 0.0f;
                const bool firstDirectionHit = otherMesh->getDistance(
                    otherLod, false, otherTransform, otherInverse, firstPoint, edge,
                    firstNormal, firstHit, planeDistance, alongDistance, &otherMaterial, faceInfo,
                    true, false);

                Vec3 reverseEdge;
                reverseEdge.x = -edge.x;
                reverseEdge.y = -edge.y;
                reverseEdge.z = -edge.z;
                const bool reverseDirectionHit = otherMesh->getDistance(
                    otherLod, false, otherTransform, otherInverse, secondPoint, reverseEdge,
                    normal, hitPosition, planeDistance, alongDistance, &otherMaterial, faceInfo,
                    true, false);

                if (firstDirectionHit)
                {
                    if (reverseDirectionHit)
                    {
                        const Real nx=add(wide(firstNormal.x),wide(normal.x));
                        const Real nz=add(wide(firstNormal.z),wide(normal.z));
                        normal.x = store(nx);
                        normal.y = 0.0f;
                        normal.z = store(nz);
                        const Vector hit=times(plus(load(firstHit),load(hitPosition)),wide(0.5f));
                        hitPosition=stored(hit);
                        const Real horizontalSq=add(mul(nx,nx),mul(nz,nz));
                        if (greater(mul(wide(s_edgeNormalFallback),wide(s_edgeNormalFallback)),horizontalSq))
                            normal=stored(minus(translation(*objectTransform),{hit.x,wide(hitPosition.y),hit.z}));
                        normalize(normal);
                    }
                    else
                    {
                        normal = firstNormal;
                        hitPosition = firstHit;
                    }
                    rootNode->addAccelerationAtAbsolutePosition(
                        hitPosition, collisionScale(normal, s_edgePushScale));
                }
                continue;
            }

            bool collisionFound;
            int ownMaterial;
            if (mode == 2)
            {
                Ray3 ray;
                ray.origin = rayStart;
                ray.direction = collisionAdd(motion, rotatedVertex);
                const LocalBoundingBox* const otherBox =
                    static_cast<const LocalBoundingBox*>(otherMesh->getBoundingBox(otherLod));
                collisionFound = otherBox->intersectRay(
                    ray, otherTransform, hitPosition, &normal);
                if (!collisionFound)
                    continue;

                normalize(normal);
                normal.x = -normal.x;
                normal.y = -normal.y;
                normal.z = -normal.z;
                const Real separation=dot(load(stored(difference(hitPosition,treeContactPoint))),load(normal));
                separatingFloor=store(separation);
                if (std::fabs(separatingFloor)>treeRadius)
                    continue;
                planeDistance=store(sub(wide(treeRadius),separation));
                alongDistance = planeDistance;

                IObject* const otherRootObject = getRootParent(other);
                if (otherRootObject)
                {
                    IArmorGLComp* const armor = static_cast<IArmorGLComp*>(
                        L::armorComponent(otherRootObject));
                    if (armor)
                        otherMaterial = armor->getDefaultMaterial();
                }
                if (object->hasCollisionLod(4))
                    ownMaterial = mesh->getMaterialForVertex(4, 0);
                else
                    ownMaterial = mesh->getMaterialForVertex(1, 0);
            }
            else
            {
                collisionFound = otherMesh->getDistance(
                    otherLod, false, otherTransform, otherInverse, rayStart, rayDirection,
                    normal, hitPosition, planeDistance, alongDistance, &otherMaterial, faceInfo,
                    true, false);
                if (!collisionFound)
                    continue;
                ownMaterial = mesh->getMaterialForVertex(1, iteration);
            }

            const Vec3& objectTangent = rootNode->getTangentSpeed(hitPosition);
            const Vec3& otherTangent = otherRootNode->getTangentSpeed(hitPosition);
            Vec3 relativeSpeed;
            relativeSpeed.x = objectTangent.x - otherTangent.x;
            relativeSpeed.y = objectTangent.y - otherTangent.y;
            relativeSpeed.z = objectTangent.z - otherTangent.z;

            if ((mode == 2 || s_rejectSeparatingHits == 1)
                && greater(wide(0),dot(difference(objectTangent,otherTangent),load(normal))))
                continue;
            const float penetration = planeDistance;
            const Real speedSq=squaredXYZ(load(relativeSpeed));

            if (greater(speedSq,wide(0.1f)) || otherMaterial == 666)
            {
                if (otherResponse->getClassID() != CID_StaticResponsePhysics
                    && otherRootNode->getMass() > rootNode->getMass())
                    collisionAssignWeak(m_sharedF4, other);

                const Vec3 objectRelativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(*objectTransform));
                const Vec3 objectReportedSpeed=stored(times(load(relativeSpeed),add(wide(m_hardPush),wide(1))));
                const bool objectRejected = !object->handleCollision(
                    other, objectReportedSpeed, normal, objectRelativeHit,
                    ownMaterial, otherMaterial, 0, faceInfo);

                const Vec3 otherRelativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(otherTransform));
                Vec3 otherReportedSpeed=stored(times(load(relativeSpeed),add(wide(m_hardPush),wide(1))));
                otherReportedSpeed.x = -otherReportedSpeed.x;
                otherReportedSpeed.y = -otherReportedSpeed.y;
                otherReportedSpeed.z = -otherReportedSpeed.z;
                if (other->handleCollision(object, otherReportedSpeed, normal, otherRelativeHit,
                                           otherMaterial, ownMaterial, faceInfo, 0) != true
                    || objectRejected)
                    continue;
            }

            if (responseIsStatic)
                otherRootNode->setIsInAir(false);
            else if (otherResponseIsStatic)
                rootNode->setIsInAir(false);

            IResponsePhysics* effectResponse = otherRootResponse;
            if (rootResponseCid == CID_ResponsePhysics)
            {
                effectResponse = rootResponse;
                if (otherRootResponseCid == rootResponseCid)
                {
                    if (reinterpret_cast<uintptr_t>(otherRootResponse)
                        < reinterpret_cast<uintptr_t>(rootResponse))
                        effectResponse = otherRootResponse;
                }
            }

            const float effectSpeedSq=store(squaredXYZ(load(relativeSpeed)));
            const float objectEffectSpeed = objectNode->getHandleCollisionSpeed();
            const float otherEffectSpeed = otherNode->getHandleCollisionSpeed();
            if (greaterEqual(wide(effectSpeedSq),mul(wide(objectEffectSpeed),wide(objectEffectSpeed)))
                && greaterEqual(wide(effectSpeedSq),mul(wide(otherEffectSpeed),wide(otherEffectSpeed))))
            {
                static_cast<ResponsePhysics*>(effectResponse)->addEffect(
                    ownMaterial, otherMaterial, relativeSpeed, effectSpeedSq,
                    hitPosition, normal);
            }

            float ownShare;
            float otherShare;
            if (rootNode->getIsSleeping())
            {
                ownShare = 0.0f;
                otherShare = -1.0f;
            }
            else if (otherRootNode->getIsSleeping())
            {
                ownShare = 1.0f;
                otherShare = 0.0f;
            }
            else
            {
                const float otherMass = otherRootNode->getMass();
                const float objectMass = rootNode->getMass();
                ownShare=store(div(wide(otherMass),add(wide(otherRootNode->getMass()),wide(objectMass))));
                if (!isParticle)
                    ownShare=store(clampedShare(ownShare,s_minImpulseShare));
                otherShare=store(sub(wide(ownShare),wide(1)));
            }

            float impulseOwnShare = ownShare;
            float impulseOtherShare = otherShare;
            float depthOwnShare = ownShare;
            float depthOtherShare = otherShare;
            if (!isParticle)
            {
                if (rootNode->getSleepiness() || responseIsStatic)
                {
                    if (!otherRootNode->getSleepiness() && !otherResponseIsStatic)
                    {
                        const float objectMass = rootNode->getMass();
                        const float impact=store(mul(dot(load(normal),load(relativeSpeed)),-wide(objectMass)));
                        if (greater(wide(impact),mul(wide(otherRootNode->getMass()),wide(s_collisionWakeMassFactor))))
                        {
                            otherRootNode->setIsAwake();
                            const float otherMass = otherRootNode->getMass();
                            const float ratio=store(div(wide(otherMass),add(wide(objectMass),wide(otherMass))));
                            const Real share=clampedShare(ratio,s_minImpulseShare);
                            impulseOwnShare=store(share);
                            impulseOtherShare=store(sub(share,wide(1)));
                        }
                    }
                }
                else
                {
                    const float otherMass = otherRootNode->getMass();
                    const float impact=store(mul(dot(load(normal),load(relativeSpeed)),-wide(otherMass)));
                    if (greater(wide(impact),mul(wide(rootNode->getMass()),wide(s_collisionWakeMassFactor))))
                    {
                        rootNode->setIsAwake();
                        const float objectMass = rootNode->getMass();
                        const float ratio=store(div(wide(otherMass),add(wide(objectMass),wide(otherMass))));
                        const Real share=clampedShare(ratio,s_minImpulseShare);
                        impulseOwnShare=store(share);
                        impulseOtherShare=store(sub(share,wide(1)));
                    }
                }

                if (greater(bf2x87::abs(dot(load(normal),load(relativeSpeed))),wide(s_equalShareNormalSpeed))
                    && !responseIsStatic && !otherResponseIsStatic)
                {
                    depthOwnShare = 0.5f;
                    depthOtherShare = -0.5f;
                }
            }

            if (rootNode->getIsPlatformPhysics())
                impulseOwnShare = 0.0f;
            if (otherRootNode->getIsPlatformPhysics())
                impulseOtherShare = 0.0f;

            if (fabsf(impulseOwnShare) > FLT_EPSILON)
            {
                const Vec3 relativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(*objectTransform));
                response->impulseOn(relativeHit,
                                    collisionScale(relativeSpeed, impulseOwnShare), normal,
                                    penetration * depthOwnShare, ownMaterial, otherMaterial);
            }
            if (fabsf(impulseOtherShare) > FLT_EPSILON)
            {
                const Vec3 relativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(otherTransform));
                otherResponse->impulseOn(relativeHit,
                                         collisionScale(relativeSpeed, impulseOtherShare), normal,
                                         penetration * depthOtherShare,
                                         ownMaterial, otherMaterial);
            }
        }
    }
