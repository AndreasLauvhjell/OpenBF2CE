// [TEMP] [CHOSEN, not recovered] Helicopter expressions transcribed at the ELF's widths.
static void heliCases()
{
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4000;++i) {
            const Vec3 a={sample(i),sample(i+1),sample(i+2)},b={sample(i+3),sample(i+4),sample(i+5)};
            Vec3 actual=a,expected=a;
            InstructionNumber sum=static_cast<InstructionNumber>(a.y)*a.y;
            sum=sum+static_cast<InstructionNumber>(a.x)*a.x;
            sum=sum+static_cast<InstructionNumber>(a.z)*a.z;
            InstructionNumber unit=1.0L-sum;
            if (!(static_cast<InstructionNumber>(1.1920929e-07f)>std::fabs(unit))) {
                if (1.1920929e-07f>std::fabs(static_cast<float>(sum))) expected={0,0,0};
                else {
                    InstructionNumber inverse=1.0L/planeRoot(sum);
                    expected={static_cast<float>(a.x*inverse),static_cast<float>(a.y*inverse),static_cast<float>(inverse*a.z)};
                }
            }
            t::normal3(actual);
            equal("002B5883/002CAB3D",actual.x,expected.x);
            equal("002B5883/002CAB4B",actual.y,expected.y);
            equal("002B5886/002CAB4E",actual.z,expected.z);
            const float matrix[16]={a.z,b.x,b.y,0,b.z,a.x,a.y,0,b.x,a.z,b.z,0,0,0,0,1};
            actual=t::transform(a,matrix);
            float* components[]={&expected.x,&expected.y,&expected.z};
            for (unsigned k=0;k<3;++k) {
                InstructionNumber xy=static_cast<InstructionNumber>(matrix[4+k])*a.y;
                xy=xy+static_cast<InstructionNumber>(matrix[k])*a.x;
                xy=xy+static_cast<InstructionNumber>(matrix[8+k])*a.z;
                *components[k]=static_cast<float>(xy);
            }
            equal("002B5AB7/002CA91C",actual.x,expected.x);
            equal("002B5ADF/002CA939",actual.y,expected.y);
            equal("002B5AE5/002CA93C",actual.z,expected.z);
            InstructionNumber difference=static_cast<InstructionNumber>(a.y)-b.y;
            if (-1.0L>difference) difference=-1;
            else if (difference>1.0L) difference=1;
            equal("002B5C5B",t::pitchArgument(a.y,b.y),static_cast<float>(difference));
            const InstructionNumber sine=dot(a,b);
            InstructionNumber rate=sine/static_cast<InstructionNumber>(.03f);
            if (-static_cast<InstructionNumber>(.1f)>rate) rate=-static_cast<InstructionNumber>(.1f);
            else if (rate>static_cast<InstructionNumber>(.1f)) rate=static_cast<InstructionNumber>(.1f);
            equal("002B5CD8",t::pitchRate(sine,.03f),static_cast<float>(rate));
        }
    }
}
