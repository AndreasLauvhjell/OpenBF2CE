// [TEMP] [CHOSEN, not recovered] Independent medium-entry instruction models.
static long double mediumAcos(float argument)
{
    // The chosen library value is shared; argument and consumption are modelled here.
    const auto bits=bf2x87::libraryResult(bf2x87::transcendental::Op::Acosf,argument);
    long double value=0;
    std::memcpy(&value,&bits.sig,8);
    std::memcpy(reinterpret_cast<unsigned char*>(&value)+8,&bits.se,2);
    return value;
}
static float mediumHeading(const Vec2& delta,float distance,const Vec2& forward,float& along,
                           bool storedProduct,bool storedSign)
{
    // ELF 002BA874..002BA96E; 002BE4F8..002BE5F8 spills the first forward product.
    InstructionNumber inverse=InstructionNumber(1)/distance;
    InstructionNumber x=inverse*delta.x,z=inverse*delta.y;
    InstructionNumber side=z*(-static_cast<InstructionNumber>(forward.x));
    side=side+x*forward.y;
    InstructionNumber product=static_cast<InstructionNumber>(forward.x)*x;
    if (storedProduct) product=static_cast<float>(product);
    InstructionNumber dot=static_cast<InstructionNumber>(forward.y)*z;
    dot=dot+product;
    along=static_cast<float>(dot);
    if (-1.0L>side) side=-1;
    else if (side>1.0L) side=1;
    const float argument=static_cast<float>(side);
    InstructionNumber angle=mediumAcos(argument);
    angle=angle-static_cast<InstructionNumber>(1.5707964f);
    const float copy=static_cast<float>(angle);
    const InstructionNumber signInput=storedSign ? static_cast<InstructionNumber>(copy) : angle;
    if (along<0) {
        const InstructionNumber sign=signInput>0 ? 1 : 0>signInput ? -1 : 0;
        InstructionNumber reversed=sign*static_cast<InstructionNumber>(3.1415927f);
        reversed=reversed-copy;
        return static_cast<float>(reversed);
    }
    return copy;
}
static Vec3 mediumCrossNormal(const Vec3& a,const Vec3& b,bool storedZero,
                             unsigned storedSquares,bool storedUnit)
{
    // ELF 002BAC22..002BADC7. The soldier's distinct product spills are in lying_oracle.h.
    InstructionNumber x=static_cast<InstructionNumber>(a.y)*b.z;
    x=x-static_cast<InstructionNumber>(a.z)*b.y;
    InstructionNumber y=static_cast<InstructionNumber>(a.z)*b.x;
    y=y-static_cast<InstructionNumber>(a.x)*b.z;
    InstructionNumber z=static_cast<InstructionNumber>(a.x)*b.y;
    z=z-static_cast<InstructionNumber>(a.y)*b.x;
    Vec3 result={static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)};
    if (storedSquares&1) x=result.x;
    if (storedSquares&2) y=result.y;
    if (storedSquares&4) z=result.z;
    InstructionNumber sum=y*y;
    sum=sum+x*x;sum=sum+z*z;
    InstructionNumber unit=sum-1.0L;
    if (storedUnit) unit=static_cast<float>(unit);
    if (static_cast<InstructionNumber>(1.1920929e-07f)>std::fabs(unit)) return result;
    const InstructionNumber zero=storedZero ? static_cast<InstructionNumber>(static_cast<float>(sum)) : sum;
    if (static_cast<InstructionNumber>(1.1920929e-07f)>std::fabs(zero)) return {0,0,0};
    InstructionNumber inverse=1.0L/planeRoot(sum);
    return {static_cast<float>(result.x*inverse),static_cast<float>(result.y*inverse),
            static_cast<float>(inverse*result.z)};
}
static void mediumCases()
{
    unsigned partialDotDifferences=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        if (mode==FE_TONEAREST) {
            // ELF 002BE968..002BE98D: the stored sum rounds up to epsilon.
            volatile float forwardX=5.4772258e-8f,forwardZ=0.00034526698f;
            const Vec3 up={0,1,0},forward={forwardX,0,forwardZ};
            equal("002BE968 live zero test",m::crossNormal(up,forward,false).x,0);
            equal("002BE968 stored zero test",m::crossNormal(up,forward,true).x>0,true);
        }
        for (unsigned i=0;i<512;++i) {
            const Vec3 a={sample(i)/32768.0f,sample(i+1)/32768.0f,sample(i+2)/32768.0f},
                       b={sample(i+3)/32768.0f,sample(i+4)/32768.0f,sample(i+5)/32768.0f};
            // ELF 002B8EAD..002B8F96: both aim dots are live until the argument store.
            InstructionNumber cosine=dot(a,b);
            if (-1.0L>cosine) cosine=-1;
            else if (cosine>1.0L) cosine=1;
            InstructionNumber error=mediumAcos(static_cast<float>(cosine));
            error=error-static_cast<InstructionNumber>(1.5707964f);
            equal("002B8F13/002B8F7C",t::aimError(a,b),static_cast<float>(error));
            // ELF 002BF493/002BF4AD store quotients without popping them.
            const Vec2 delta={a.x,a.z};
            const double time=1.0/60.0;
            const float speed=3.1234567f,distance=.75f;
            Vec3 position,forward;
            m::followSoldier(position,forward,b,delta,distance,time,speed);
            InstructionNumber x=static_cast<InstructionNumber>(delta.x)/distance,
                                 z=static_cast<InstructionNumber>(delta.y)/distance;
            const float dt=static_cast<float>(time);
            InstructionNumber px=x*dt,pz=static_cast<InstructionNumber>(dt)*z;
            px=px*speed;px=static_cast<InstructionNumber>(b.x)+px;
            pz=pz*speed;pz=static_cast<InstructionNumber>(b.z)+pz;
            equal("002BF493",forward.x,static_cast<float>(x));
            equal("002BF4AD",forward.z,static_cast<float>(z));
            equal("002BFA55/002BF4DF",position.x,static_cast<float>(px));
            equal("002BFA55/002BF4E5",position.z,static_cast<float>(pz));
            for (bool partial : {false,true}) {
                float actualDot,expectedDot;
                const float actual=m::heading({a.x,a.z},.75f,{b.x,b.z},actualDot,partial,partial);
                const float expected=mediumHeading({a.x,a.z},.75f,{b.x,b.z},expectedDot,partial,partial);
                equal("002BA929/002BB857/002BD7AC/002BE5AD",actual,expected);
                equal("002BA920/002BE574",actualDot,expectedDot);
                float other;
                mediumHeading({a.x,a.z},.75f,{b.x,b.z},other,!partial,partial);
                if (std::isfinite(other)&&std::isfinite(expectedDot)&&other!=expectedDot)
                    ++partialDotDifferences;
            }
            for (unsigned variant=0;variant<4;++variant) {
                const bool zero=variant==1 || variant==3;
                const unsigned squares=variant==2 ? 5 : 0;
                const bool unit=variant==3;
                const Vec3 actual=m::crossNormal(a,b,zero,squares,unit),
                           expected=mediumCrossNormal(a,b,zero,squares,unit);
                equal("002BAC8C/002BCB1A",actual.x,expected.x);
                equal("002BAC9A/002BCB60",actual.y,expected.y);
                equal("002BACA4/002BCB72",actual.z,expected.z);
            }
        }
    }
    equal("002BE54E partial-dot cases distinguish the store",partialDotDifferences>0,true);
}
