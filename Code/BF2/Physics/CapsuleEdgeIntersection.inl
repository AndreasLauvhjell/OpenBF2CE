// [INFERRED] Fragment of GeomUtil.cpp. ELF 083AB170..083AB9BF.
    using namespace response_arithmetic;
    using bf2x87::add;
    using response_arithmetic::dot;
    const float edgeLength=store(root(squared(load(edgeAxis)))); // ELF SQRTF 083AB9B3
    if (greaterEqual(wide(FLT_EPSILON),wide(edgeLength))) return 0;
    const Real edgeInverse=div(wide(1),wide(edgeLength));
    Vec3 z=stored(response_arithmetic::times(load(edgeAxis),edgeInverse)),x{},y{};
    generateOrthonormalBasis(x,y,z,true);

    // 083AB242..083AB2B2 measures the projected axis, retaining its three dots.
    const Real qx=dot(load(x),load(axis)),qy=dot(load(y),load(axis)),qz=dot(load(axis),load(z));
    const float sx=store(qx),sy=store(qy),sz=store(qz);
    const Real speed=root(add(mul(qz,qz),add(mul(qy,qy),mul(qx,qx)))); // ELF SQRTF 083AB99F
    if (greaterEqual(wide(FLT_EPSILON),speed)) return 0;
    const Real inverse=div(wide(1),speed);
    const float inverseSpeed=store(inverse);
    const float nx=store(mul(inverse,wide(sx)));
    const Real ny=mul(wide(inverseSpeed),wide(sy));
    const Real liveNz=mul(wide(inverseSpeed),wide(sz));
    const float nz=store(liveNz);
    store(ny);
    const Vector relative=difference(start,edgeStart);
    stored(relative);
    const Real px=dot(load(x),relative),py=dot(load(y),relative),pz=dot(relative,load(z));
    store(px); store(py);
    const float savedZ=store(pz);
    const Real radiusSquared=mul(wide(radius),wide(radius));
    if (greaterEqual(bf2x87::abs(liveNz),wide(0.99999988f))) {
        const Real along=dot(load(edgeAxis),load(axis));
        const Real remainder=sub(sub(radiusSquared,mul(px,px)),mul(py,py));
        if (less(along,wide(0)) && greaterEqual(remainder,wide(0))) {
            const Real height=root(remainder); // ELF SQRTF 083AB4D0
            times[0]=store(mul(add(wide(savedZ),height),wide(inverseSpeed)));
            // 083AB4B7 rounds the second negative-direction numerator before its product.
            const float numerator=store(add(sub(wide(edgeLength),wide(savedZ)),height));
            times[1]=store(mul(wide(-numerator),wide(inverseSpeed)));
            return 2;
        }
        if (!greater(along,wide(0)) || !greaterEqual(remainder,wide(0))) return 0;
        const Real height=root(remainder); // ELF SQRTF 083AB474
        times[0]=store(mul(-add(wide(savedZ),height),wide(inverseSpeed)));
        times[1]=store(mul(add(sub(wide(edgeLength),wide(savedZ)),height),wide(inverseSpeed)));
        return 2;
    }

    const Real a=add(mul(ny,ny),mul(wide(nx),wide(nx)));
    const Real b=add(mul(wide(nx),px),mul(ny,py));
    const float savedB=store(b);
    const Real c=sub(add(mul(py,py),mul(px,px)),radiusSquared);
    const Real discriminant=sub(mul(b,b),mul(a,c));
    if (less(discriminant,wide(0))) return 0;
    int count=0;
    const auto append=[&](Real value) { times[count++]=store(mul(value,wide(inverseSpeed))); };
    const auto coordinate=[&](Real value) { return add(mul(value,wide(nz)),wide(savedZ)); };
    if (!greater(discriminant,wide(0))) {
        const Real value=div(-wide(savedB),a),at=coordinate(value);
        if (greaterEqual(at,wide(0)) && greaterEqual(wide(edgeLength),at)) {
            append(value); return 1;
        }
    } else {
        const Real height=root(discriminant),inverseA=div(wide(1),a); // ELF SQRTF 083AB912
        for (Real value:{mul(sub(-wide(savedB),height),inverseA),mul(sub(height,wide(savedB)),inverseA)}) {
            const Real at=coordinate(value);
            if (greaterEqual(at,wide(0)) && greaterEqual(wide(edgeLength),at)) append(value);
        }
        if (count==2) return 2;
    }

    // Each cap's linear coefficient spills; its constant/discriminant remain extended.
    const float startB=store(add(mul(wide(savedZ),wide(nz)),wide(savedB)));
    const Real startC=add(mul(wide(savedZ),wide(savedZ)),c);
    const Real startD=sub(mul(wide(startB),wide(startB)),startC);
    if (greater(startD,wide(0))) {
        const Real height=root(startD); // ELF SQRTF 083AB879
        for (Real value:{sub(-wide(startB),height),sub(height,wide(startB))}) {
            if (greaterEqual(wide(0),coordinate(value))) append(value);
            if (count==2) return 2;
        }
    } else if (ordered(startD,wide(0)) && startD==wide(0)) {
        if (greaterEqual(wide(0),coordinate(-wide(startB)))) append(-wide(startB));
        if (count==2) return 2;
    }
    const float endB=store(sub(wide(startB),mul(wide(edgeLength),wide(nz))));
    const Real endC=add(startC,mul(sub(wide(edgeLength),add(wide(savedZ),wide(savedZ))),wide(edgeLength)));
    const Real endD=sub(mul(wide(endB),wide(endB)),endC);
    if (greater(endD,wide(0))) {
        const Real height=root(endD); // ELF SQRTF 083AB7FD
        for (Real value:{sub(-wide(endB),height),sub(height,wide(endB))}) {
            if (greaterEqual(coordinate(value),wide(edgeLength))) append(value);
            if (count==2) return 2;
        }
    } else if (ordered(endD,wide(0)) && endD==wide(0)) {
        if (greaterEqual(coordinate(-wide(endB)),wide(edgeLength))) append(-wide(endB));
    }
    return count;
