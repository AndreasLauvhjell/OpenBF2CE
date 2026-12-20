// [TEMP] [CHOSEN, not recovered] Independent order and sensing instruction cases.
static bool eventNormal(Vec2& value,long double square,bool refuseZero)
{
    // ELF 001BD8F7..001BD98C / 001BDAD8..001BDB93.
    InstructionNumber distance=InstructionNumber(square)-1;
    if (static_cast<long double>(1.1920929e-07f)>std::fabs(distance)) return true;
    const float saved=static_cast<float>(square);
    if (1.4210855e-14f>std::fabs(saved)) { value={0,0};return !refuseZero; }
    long double root;__asm__ volatile("fsqrt":"=t"(root):"0"(square));
    if (std::isnan(root)) root=::sqrtf(saved);
    InstructionNumber inverse=InstructionNumber(1.0L)/root;
    value={static_cast<float>(value.x*inverse),static_cast<float>(inverse*value.y)};
    return true;
}
static void eventCases()
{
    namespace event=dice::hfe::ai::event_arithmetic;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<6000;++i) {
            Vec3 a={sample(i),sample(i+1),sample(i+2)},b={sample(i+3),sample(i+4),sample(i+5)};
            if (i%4==0) { b=a;b.z=std::nextafter(a.z,std::numeric_limits<float>::infinity()); }
            if (i%5==0) { a={1.1920929e-07f,1.1920929e-07f,1.1920929e-07f};b={-1e-20f,0,0}; }
            InstructionNumber dx=static_cast<InstructionNumber>(a.x)-b.x;
            InstructionNumber dy=static_cast<InstructionNumber>(a.y)-b.y;
            InstructionNumber dz=static_cast<InstructionNumber>(a.z)-b.z;
            const float savedZ=static_cast<float>(dz);
            const bool same=static_cast<InstructionNumber>(1.1920929e-07f)>=std::fabs(dx)
                &&static_cast<InstructionNumber>(1.1920929e-07f)>=std::fabs(dy)
                &&1.1920929e-07f>=std::fabs(savedZ);
            equal("001A6A00..001A6A56/001A6FB9..001A7021",event::samePosition(a,b),same);
            InstructionNumber reversedX=static_cast<InstructionNumber>(b.x)-a.x;
            const bool requestSame=static_cast<InstructionNumber>(1.1920929e-07f)>=std::fabs(reversedX)
                &&static_cast<InstructionNumber>(1.1920929e-07f)>=std::fabs(dy)
                &&1.1920929e-07f>=std::fabs(savedZ);
            equal("001A6FB9..001A7021",event::samePosition(a,b,true),requestSame);
            InstructionNumber square=dx*dx;square=square+dz*dz;
            Vec2 expected={static_cast<float>(dx),static_cast<float>(dz)},actual=expected;
            const bool ok=eventNormal(expected,square,true);
            equal("001BD913..001BD98C",event::normalize(actual,square,true),ok);
            equal("001BD98A",actual.x,expected.x);equal("001BD98C",actual.y,expected.y);
            int quadrants[2]={17,18},wanted[2]={17,18};
            if (ok) {
                InstructionNumber p=static_cast<InstructionNumber>(expected.x)*.70710677f;
                p=p+static_cast<InstructionNumber>(expected.y)*.70710677f;
                InstructionNumber q=static_cast<InstructionNumber>(expected.y)*-.70710677f;
                q=q+static_cast<InstructionNumber>(expected.x)*.70710677f;
                wanted[0]=!(0>p) ? !(0>q) : (0>q)+2;
                p=static_cast<InstructionNumber>(expected.x)*0.0L;p=p+static_cast<InstructionNumber>(expected.y);
                q=static_cast<InstructionNumber>(expected.y)*0.0L;q=q+static_cast<InstructionNumber>(expected.x);
                wanted[1]=!(0>p) ? (0>q)*3+4 : (0>q)+5;
            }
            equal("001BD93F/001BDA10",event::quadrants(a.x,a.z,b.x,b.z,quadrants),ok);
            equal("001BD9D6",quadrants[0],wanted[0]);equal("001BDA0D",quadrants[1],wanted[1]);
            square=static_cast<InstructionNumber>(a.x)*a.x;
            square=square+static_cast<InstructionNumber>(a.z)*a.z;
            expected={a.x,a.z};actual=expected;
            eventNormal(expected,square,false);event::normalize(actual,square,false);
            equal("001BDB91",actual.x,expected.x);equal("001BDB93",actual.y,expected.y);
            InstructionNumber dot=static_cast<InstructionNumber>(expected.y)*b.z;
            dot=dot+static_cast<InstructionNumber>(expected.x)*b.x;
            equal("001BDB66..001BDB6A",event::focus(actual,{b.x,b.z}),dot>static_cast<InstructionNumber>(.9848f));
        }
    }
}
