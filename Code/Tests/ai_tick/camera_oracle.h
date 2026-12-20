// [TEMP] [CHOSEN, not recovered] Engine-image angle and boundary-store cases.
static void cameraCases()
{
    namespace c=dice::hfe::ai::camera_arithmetic;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        InstructionNumber live=1.0L+9.31322574615478515625e-10L;
        const float copy=static_cast<float>(live);
        equal("084142AA no angle store",c::fold(bf2x87::wide(live))!=c::fold(bf2x87::wide(copy)),true);
        for (unsigned i=0;i<2048;++i) {
            InstructionNumber angle=static_cast<InstructionNumber>(sample(i))/32768.0L;
            angle=angle+9.31322574615478515625e-10L;
            InstructionNumber sign=angle>0 ? 1 : 0>angle ? -1 : 0;
            InstructionNumber folded=sign*static_cast<InstructionNumber>(3.1415927f);
            folded=folded-angle;
            equal("08413D14/08414050/084142D0",c::fold(bf2x87::wide(angle)),folded);
            // bf2 0840C43C/47C/4BC/4FC store the argument to double before floor/ceil.
            InstructionNumber value=static_cast<InstructionNumber>(sample(i+1));
            value=value+9.31322574615478515625e-10L;
            volatile double argument=static_cast<double>(value);
            for (bool maximum : {false,true}) {
                volatile double integral=maximum ? std::ceil(argument) : std::floor(argument);
                volatile float result=static_cast<float>(integral);
                const int expected=std::isnan(result)||result>=2147483648.0L||result<-2147483648.0L
                    ? (-2147483647-1) : static_cast<int>(result);
                equal("0840C444/484/4C4/504",c::primaryBoundary(bf2x87::wide(value),maximum),expected);
            }
        }
    }
}
