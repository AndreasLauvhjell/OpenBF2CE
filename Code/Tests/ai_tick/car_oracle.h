// [TEMP] [CHOSEN, not recovered] Car inline expressions at the listing's store widths.
static void carCases()
{
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        volatile float zero=0,one=1;
        equal("0019DADD unordered",dice::hfe::ai::navigation_arithmetic::hearingSpeedRatio(zero,0),1.0f);
        equal("0019DADD unordered divisor",dice::hfe::ai::navigation_arithmetic::hearingSpeedRatio(one,
            std::numeric_limits<long double>::quiet_NaN()),1.0f);
        for (unsigned i=0;i<4000;++i) {
            const Vec3 a={sample(i),sample(i+1),sample(i+2)},b={sample(i+3),sample(i+4),sample(i+5)};
            Vec2 normal={a.x,a.y},expectedNormal=normal;
            InstructionNumber sum=static_cast<InstructionNumber>(a.y)*a.y;
            sum=sum+static_cast<InstructionNumber>(a.x)*a.x;
            InstructionNumber unit=sum-1.0L;
            if (!(static_cast<InstructionNumber>(1.1920929e-07f)>std::fabs(unit))) {
                if (static_cast<InstructionNumber>(1.4210855e-14f)>std::fabs(static_cast<float>(sum))) expectedNormal={0,0};
                else {
                    InstructionNumber inv=1.0L/planeRoot(sum);
                    expectedNormal={static_cast<float>(a.x*inv),static_cast<float>(inv*a.y)};
                }
            }
            t::carNormal(normal);
            equal("002AF037",normal.x,expectedNormal.x);equal("002AF039",normal.y,expectedNormal.y);
            InstructionNumber dx=static_cast<InstructionNumber>(a.x)-b.x;
            InstructionNumber dy=static_cast<InstructionNumber>(a.y)-b.y;
            InstructionNumber dz=static_cast<InstructionNumber>(a.z)-b.z;
            InstructionNumber xy=dy*dy;xy=xy+dx*dx;
            InstructionNumber squared=dz*dz;squared=squared+xy;
            equal("002AC29E",t::distance3(a,b),planeRoot(squared));
            // 002AFC26..002AFC73: projection and miss remain on the x87 stack.
            InstructionNumber along=static_cast<InstructionNumber>(a.x)*b.x;
            along=along+static_cast<InstructionNumber>(a.y)*b.y;
            InstructionNumber px=static_cast<InstructionNumber>(a.x)*along;
            px=px*b.z;px=px+a.z;px=px-b.x;
            InstructionNumber py=along*a.y;
            py=py*b.z;py=py+b.z;py=py-b.y;
            InstructionNumber miss=py*py;miss=miss+px*px;
            equal("002AFC73/002AFD01",t::projectionMiss({a.x,a.y},along,b.z,{a.z,b.z},{b.x,b.y}),miss);
            // 001942D9..001942ED: do not round speed before multiplying by the timestep.
            InstructionNumber range=along*static_cast<InstructionNumber>(b.z);
            if (!(range>3.0L)) range=3;
            equal("001942ED",dice::hfe::ai::navigation_arithmetic::lookAheadRange(along,b.z),static_cast<float>(range));
            // 0019DAC9..0019DADD: compare the live quotient; unordered chooses one.
            InstructionNumber hearing=static_cast<InstructionNumber>(a.x)/along;
            if (!(hearing>1.0L)) hearing=1;
            equal("0019DADD",dice::hfe::ai::navigation_arithmetic::hearingSpeedRatio(a.x,along),static_cast<float>(hearing));
            for (bool add : {false,true}) {
                // 002ABED2..002AC09A: stored components, live squares and reciprocal.
                InstructionNumber x=static_cast<InstructionNumber>(a.y)*a.x;
                InstructionNumber y=static_cast<InstructionNumber>(a.y)*a.y;
                InstructionNumber z=static_cast<InstructionNumber>(a.y)*a.z;
                InstructionNumber rx=static_cast<InstructionNumber>(b.x)*b.z;
                InstructionNumber ry=static_cast<InstructionNumber>(b.y)*b.z;
                InstructionNumber rz=static_cast<InstructionNumber>(b.z)*b.z;
                x=add ? x+rx : x-rx;y=add ? y+ry : y-ry;z=add ? z+rz : z-rz;
                Vec3 expected={static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)};
                InstructionNumber xy=y*y;xy=xy+x*x;
                InstructionNumber length=z*z;length=length+xy;
                InstructionNumber unit=1.0L-length;
                if (!(static_cast<InstructionNumber>(1.1920929e-07f)>std::fabs(unit))) {
                    const InstructionNumber zero=add ? static_cast<InstructionNumber>(static_cast<float>(length)) : length;
                    if (static_cast<InstructionNumber>(1.1920929e-07f)>std::fabs(zero)) expected={0,0,0};
                    else {
                        InstructionNumber inv=1.0L/planeRoot(length);
                        expected={static_cast<float>(expected.x*inv),static_cast<float>(expected.y*inv),static_cast<float>(inv*expected.z)};
                    }
                }
                const Vec3 actual=t::diagonal(a,b,a.y,b.z,add);
                equal("002ABED2/002AC00A",actual.x,expected.x);
                equal("002ABEE4/002AC014",actual.y,expected.y);
                equal("002ABEF4/002AC01E",actual.z,expected.z);
                // 002AC0A0..002AC12A and the backward copies: product stays live.
                const Vec3 trace=t::traceTarget(a,b,a.z,add);
                InstructionNumber tx=static_cast<InstructionNumber>(a.z)*b.x;
                InstructionNumber ty=static_cast<InstructionNumber>(a.z)*b.y;
                InstructionNumber tz=static_cast<InstructionNumber>(a.z)*b.z;
                tx=add ? static_cast<InstructionNumber>(a.x)-tx : tx+a.x;
                ty=add ? static_cast<InstructionNumber>(a.y)-ty : ty+a.y;
                tz=add ? static_cast<InstructionNumber>(a.z)-tz : tz+a.z;
                equal("002AC118",trace.x,static_cast<float>(tx));
                equal("002AC12A",trace.y,static_cast<float>(ty));
                equal("002AC11E",trace.z,static_cast<float>(tz));
            }
            float angle=a.x,expectedAngle=angle;
            if (std::fabs(angle)>1.5707964f) {
                const InstructionNumber sign=angle>0 ? 1.0L : angle<0 ? -1.0L : 0.0L;
                InstructionNumber folded=static_cast<InstructionNumber>(3.1415927f)-std::fabs(angle);
                folded=sign*folded;expectedAngle=static_cast<float>(folded);
            }
            t::reverse(angle);equal("002AE464",angle,expectedAngle);
            InstructionNumber remainder=1.0L-static_cast<InstructionNumber>(a.y);
            InstructionNumber scale=static_cast<InstructionNumber>(b.y)-2.0L;
            scale=remainder*scale;scale=static_cast<InstructionNumber>(b.y)-scale;
            equal("002ADCC5/002AE8F4",t::spaceSpeed(a.y,b.y),static_cast<float>(scale));
        }
    }
}
