// [TEMP] [CHOSEN, not recovered] Instruction transcriptions of movement arithmetic.
static InstructionNumber movementClamp(InstructionNumber value,float low,float high)
{ return low>value ? InstructionNumber(low) : value>high ? InstructionNumber(high) : value; }
static float movementPitch(float distance,InstructionNumber altitude,float speed,float acceleration,float forward,float rotation)
{
    // ELF 002C9C5A..002C9DAC, with the shipped .data tuning values.
    InstructionNumber q=static_cast<InstructionNumber>(distance)/50.0L;
    if (!(q<1.0L)) q=1;
    InstructionNumber value=altitude*static_cast<InstructionNumber>(.9f);
    value=1.0L-value;value=value*35.0L;value=q*value;
    value=value-speed;value=value/10.0L;value=movementClamp(value,-1,1);
    value=value*15.0L;value=value-acceleration;value=value/6.0L;
    value=movementClamp(value,-.1f,1);value=value*-static_cast<InstructionNumber>(.4f);
    value=value-forward;value=movementClamp(value,-1,1);
    value=value/static_cast<InstructionNumber>(.2f);value=movementClamp(value,-1,1);
    InstructionNumber damping=InstructionNumber(4)*rotation;damping=movementClamp(damping,-1.2f,1.2f);
    value=value*-1.0L;value=value-damping;value=movementClamp(value,-1,1);
    return static_cast<float>(value);
}
static bool movementProjection(const Vec2& p,const Vec2& o,const Vec2& d,const Vec2& n,
                               float radius,float best,InstructionNumber& along)
{
    // ELF 002CC1C7..002CC314. No predicate is rewritten as the inverse ordered comparison.
    InstructionNumber x=static_cast<InstructionNumber>(p.x)-o.x,y=static_cast<InstructionNumber>(p.y)-o.y;
    const float savedX=static_cast<float>(x),savedY=static_cast<float>(y);
    InstructionNumber square=x*x;square=square+y*y;
    InstructionNumber a=x*d.x;a=a+y*d.y;
    InstructionNumber reach=static_cast<InstructionNumber>(radius)+1.0L;
    along=a;
    if (square>reach*reach) return false;
    if (std::isnan(square)) { a=static_cast<float>(a);along=a; }
    InstructionNumber cosine=a/planeRoot(square);
    if (static_cast<InstructionNumber>(.1f)>cosine) return false;
    InstructionNumber side=static_cast<InstructionNumber>(savedX)*n.x;
    side=side+static_cast<InstructionNumber>(savedY)*n.y;
    const float copy=static_cast<float>(side);
    if (!(reach>std::fabs(copy))) return false;
    if (!(static_cast<InstructionNumber>(best)>a)) return false;
    return true;
}
static void movementCases()
{
    namespace a=dice::hfe::ai::movement_tick_arithmetic;
    const a::HeliPitchTuning tuning={35,.9f,10,15,6,.2f,1};
    // Corpus indices 6..10 propagate the positive default quiet NaN, including
    // index 8's invalid (-Inf)-(-Inf) followed by a positive input NaN.
    // FMUL by -1 preserves that sign; FCHS of the live pitch would not.
    const auto fromBits=[](std::uint32_t bits) {
        float result;std::memcpy(&result,&bits,sizeof(result));return result;
    };
    const float infinity=std::numeric_limits<float>::infinity();
    const float invalid=fromBits(0xffc00000u);
    equal("002C9DAC invalid default NaN oracle",movementPitch(1,infinity,-infinity,0,0,0),invalid);
    equal("002C9DAC invalid default NaN production",a::heliPitch(1,bf2x87::wide(infinity),-infinity,0,0,0,tuning),invalid);
    for (std::uint32_t bits:{0x7fc00000u,0xffc00000u,0x7fc01234u,0xffc05678u}) {
        const float nan=fromBits(bits);
        for (unsigned lane=0;lane<5;++lane) {
            float inputs[5]={0,0,0,0,0};inputs[lane]=nan;
            const float expected=movementPitch(1,inputs[0],inputs[1],inputs[2],inputs[3],inputs[4]);
            equal("002C9DAC single NaN oracle sign and payload",expected,nan);
            equal("002C9DAC single NaN production sign and payload",
                a::heliPitch(1,bf2x87::wide(inputs[0]),inputs[1],inputs[2],inputs[3],inputs[4],tuning),nan);
        }
    }
    for (std::uint32_t first:{0x7fc01234u,0xffc01234u,0xffc05678u})
        for (std::uint32_t second:{0xffc01234u,0x7fc01234u,0x7fc05678u}) {
            const float x=fromBits(first),y=fromBits(second);
            const std::uint32_t ax=first&0x7fffffffu,ay=second&0x7fffffffu;
            const float expected=fromBits(ax>ay ? first : ay>ax ? second : first&second);
            equal("002C9DAC two NaNs select larger significand oracle",movementPitch(1,x,0,0,0,y),expected);
            equal("002C9DAC two NaNs select larger significand production",
                a::heliPitch(1,bf2x87::wide(x),0,0,0,y,tuning),expected);
        }
    unsigned earlyStoreDifferences=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<2048;++i) {
            const float distance=std::fabs(sample(i)/1024),altitude=sample(i+1)/65536,
                        speed=sample(i+2)/1024,acceleration=sample(i+3)/1024,
                        forward=sample(i+4)/32768,rotation=sample(i+5)/65536;
            equal("002C9DAC",a::heliPitch(distance,bf2x87::wide(altitude),speed,acceleration,forward,rotation,tuning),
                  movementPitch(distance,altitude,speed,acceleration,forward,rotation));
            if (i>=6&&i<=10)
                equal("002C9DAC corpus NaN sign and payload",movementPitch(distance,altitude,speed,acceleration,forward,rotation),fromBits(0x7fc00000u));
            // ELF 002CE374..002CE3A5: floor and interpolation are live.
            InstructionNumber ground=static_cast<InstructionNumber>(speed)+acceleration;
            InstructionNumber floor=ground>rotation ? ground : InstructionNumber(rotation);
            InstructionNumber raised=static_cast<InstructionNumber>(forward)-floor;
            raised=raised*distance;raised=raised*static_cast<InstructionNumber>(.0001f);raised=raised+floor;
            equal("002CE3A5",a::raisedHeight(forward,speed,acceleration,rotation,distance),
                  raised>forward ? static_cast<float>(raised) : forward);
            // ELF 002D3633/002D3651: front numerator is binary32, denominator binary80.
            InstructionNumber numerator=static_cast<InstructionNumber>(distance)-altitude;
            const float savedNumerator=static_cast<float>(numerator);
            InstructionNumber denominator=static_cast<InstructionNumber>(speed)-altitude;
            InstructionNumber ratio=static_cast<InstructionNumber>(savedNumerator)/denominator;
            equal("002D3651",a::frontRatio(distance,altitude,speed),static_cast<float>(ratio));
            InstructionNumber unspilled=numerator/denominator;
            if (std::isfinite(ratio)&&static_cast<float>(ratio)!=static_cast<float>(unspilled)) ++earlyStoreDifferences;
            // ELF 002D36C7..002D36FD: the saved maximum and live half coexist.
            InstructionNumber maximum=static_cast<InstructionNumber>(speed)+9.31322574615478515625e-10L;
            const float saved=static_cast<float>(maximum);
            InstructionNumber half=maximum*.5L;
            InstructionNumber band=static_cast<InstructionNumber>(saved)-half;
            InstructionNumber factor=InstructionNumber(1)-altitude;
            InstructionNumber limit=factor*band;limit=static_cast<InstructionNumber>(saved)-limit;
            equal("002D36FD",a::tankSpeed(altitude,bf2x87::wide(maximum)),static_cast<float>(limit));
            volatile float directionX=.6f,directionY=.8f,radius=20;
            const Vec2 p={distance,altitude},o={forward,rotation},d={directionX,directionY},n={-directionY,directionX};
            bf2x87::Real actualAlong;InstructionNumber expectedAlong;
            const bool actual=a::obstacleProjection(p,o,d,n,20,99999,actualAlong);
            equal("002CC314",actual,movementProjection(p,o,d,n,20,99999,expectedAlong));
            if (actual) equal("002CC325",actualAlong,expectedAlong);
            // ELF 002CC8C2..002CC9E0: back root stays live; products store separately.
            InstructionNumber back=static_cast<InstructionNumber>(distance)+9.31322574615478515625e-10L;
            InstructionNumber side=(static_cast<InstructionNumber>(p.y)-o.y)*n.y;
            side=side+(static_cast<InstructionNumber>(p.x)-o.x)*n.x;
            const bool goBack=!(side>0) ? !(speed>21.0L || speed>back) : back>21.0L || back>speed;
            InstructionNumber room=goBack ? back : static_cast<InstructionNumber>(speed);
            InstructionNumber offset=20.0L>room ? room : InstructionNumber(20);
            InstructionNumber signedOffset=goBack ? -offset : offset;
            const float sx=static_cast<float>(n.x*signedOffset),sy=static_cast<float>(signedOffset*n.y);
            InstructionNumber px=static_cast<InstructionNumber>(sx)+p.x,py=static_cast<InstructionNumber>(sy)+p.y;
            Vec2 position;float storedOffset;
            a::obstacleOffset(p,o,n,radius,speed,bf2x87::wide(back),position,storedOffset);
            equal("002CC9C9",position.x,static_cast<float>(px));
            equal("002CC9D4",position.y,static_cast<float>(py));
            equal("002CC9E0",storedOffset,static_cast<float>(offset));
        }
    }
    equal("002D3633 distinguishes the numerator store",earlyStoreDifferences>0,true);
}
