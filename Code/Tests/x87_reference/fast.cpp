// [TEMP] [CHOSEN, not recovered] Adapt the production evaluator to the independent oracle corpus.
#include "fast.h"
#include "../../BF2/Platform/X87Transcendental.h"
#include <stdexcept>
namespace bf2x87 { namespace trans_detail {
transcendental::Ext binary(transcendental::Ext,transcendental::Ext,char);
transcendental::Ext roundedFloat(transcendental::Ext);
} }
namespace x87ref {
namespace fast_detail {
Ext binary(Ext a,Ext b,char op) {
    auto r=bf2x87::trans_detail::binary({a.sig,a.se},{b.sig,b.se},op);return {r.sig,r.se};
}
Ext roundedFloat(Ext a) {
    auto r=bf2x87::trans_detail::roundedFloat({a.sig,a.se});return {r.sig,r.se};
}
}
Result fast(Op op,Input in,FastWork* work) {
    namespace t=bf2x87::transcendental;
    t::Work w;
    auto result=t::evaluate(static_cast<t::Op>(op),{{in.x.sig,in.x.se},{in.y.sig,in.y.se}},&w);
    if(work){work->calls+=w.calls;work->fallbacks+=w.wider;}
    if(w.uncertified)throw std::runtime_error("uncertified engine rounding");
    return {{result.value.sig,result.value.se},result.status};
}
}
