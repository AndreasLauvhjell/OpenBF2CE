// [TEMP] [CHOSEN, not recovered] FSQRT failure and narrowed library arguments.
#include "../BF2/Physics/DragArithmetic.h"
#include "../BF2/Animation/BoneAnimation/RagDollConstraintArithmetic.h"
#include <cstdio>
#include <cerrno>
#include <cfenv>
#include <initializer_list>
using namespace bf2x87;
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
bool negativeZero(Real value)
{ return value==wide(0)&&std::signbit(storeDouble(value)); }
}
int main()
{
    using dice::hfe::world::drag_arithmetic::root;
    using dice::anim::constraint_arithmetic::rootAcross;
    const int saved=std::fegetround();
    for (int mode:{FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);
        const Real tinyFloat=mul(wide(-0x1p-126f),wide(0x1p-26f));
        const Real tinyDouble=mul(wide(-0x1p-1022),wide(0x1p-55));
        for (Real value:{tinyFloat,tinyDouble,wide(-1),wide(-std::numeric_limits<double>::infinity())}) {
            std::feclearexcept(FE_ALL_EXCEPT);
            check(isNaN(squareRoot(value)),"FSQRT sees live negative argument");
            check((std::fetestexcept(FE_INVALID)&FE_INVALID)!=0,"FSQRT negative raises invalid before narrowing");
        }
        std::feclearexcept(FE_ALL_EXCEPT); errno=0;
        const Real floatRoot=root(tinyFloat);
        check(mode==FE_DOWNWARD ? isNaN(floatRoot) : negativeZero(floatRoot),"SQRTF receives rounded argument");
        check((std::fetestexcept(FE_INVALID)&FE_INVALID)!=0,"SQRTF zero result retains FSQRT invalid");
        if (mode!=FE_DOWNWARD) check(errno==0,"FSQRT does not call host sqrtl before SQRTF negative zero");
        const Real doubleRoot=rootDouble(tinyDouble);
        check(isNaN(squareRoot(tinyDouble)),"binary64 fallback taken before narrowing");
        check(mode==FE_DOWNWARD ? isNaN(doubleRoot) : negativeZero(doubleRoot),"SQRT receives rounded argument");
        Real first=add(wide(1),wide(0x1p-30f)),second=first,third=first;
        const Real expected=wide(store(first));
        const Real across=rootAcross(tinyDouble,&first,&second,&third);
        check(first==expected&&second==expected&&third==expected,"unordered FSQRT spills retained values");
        check(mode==FE_DOWNWARD ? isNaN(across) : negativeZero(across),"rootAcross returns SQRTF negative zero");
        const Real nan=wide(std::numeric_limits<float>::quiet_NaN());
        std::feclearexcept(FE_ALL_EXCEPT);
        check(isNaN(root(nan))&&isNaN(rootDouble(nan)),"NaN reaches either library width");
        check((std::fetestexcept(FE_INVALID)&FE_INVALID)==0,"quiet NaN root and unordered test stay quiet");
        check(negativeZero(root(wide(-0.0f))),"FSQRT preserves negative zero without fallback");
        check(root(wide(4))==wide(2)&&root(wide(0))==wide(0),"finite inline root");
    }
    std::fesetround(saved);
    std::printf("root fallback: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
