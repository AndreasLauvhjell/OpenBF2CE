// [CHOSEN, not recovered] Port implementation using the local MojoShader FX2/CTAB contract.
#if defined(__APPLE__) || (defined(__linux__) && defined(BF2_GFX_DXVK)) || defined(BF2_GFX_DX11)
#include "Runtime.h"
#include "../Unsupported.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <set>
#include <stdexcept>

namespace bf2fx {
[[noreturn]] void refuse(const std::string& method,const std::string& detail) {
    // Extend executable IR only with real-effect fixtures and numerical/state-update checks;
    // never default unsupported work to zero (Runtime.h: the operation fails instead).
    bf2gfx::unsupported("bf2fx::"+method+": "+detail);
    throw Refused(method+": "+detail);
}
template<class A,class B> static A bits(B b) { static_assert(sizeof(A)==sizeof(B),"bit width"); A a;std::memcpy(&a,&b,sizeof(a));return a; }
template<class T> static bool numeric(const T& t) {return t.type>=Bool && t.type<=Float && t.cls<=3;}
static bool texture(const Type& t) {return t.type>=Texture && t.type<Sampler;}
template<class T> static uint32_t elements(const T& t) {return std::max(1u,t.elements);}
static double number(uint32_t word,uint32_t type) {return type==Float?double(bits<float>(word)):type==Bool?double(word!=0):double(bits<int32_t>(word));}
static int32_t integer(double v) {
    // [CHOSEN, not recovered] D3DX numeric setters use x86 truncation for nonfinite/out-of-range inputs.
    return !std::isfinite(v) || v<INT32_MIN || v>=2147483648.0 ? INT32_MIN:int32_t(v);
}
static uint32_t word(double v,uint32_t type) {return type==Float?bits<uint32_t>(float(v)):type==Bool?uint32_t(v!=0):bits<uint32_t>(integer(v));}
// [CHOSEN, not recovered] Struct storage: per element, each member in order, each logical member
// row padded to four words (a matrix member is logical row-major, class MATRIX_ROWS, as both
// exporters describe it and as D3DX9_25's member descriptors report it). Struct-in-struct and
// object members stop by name until a real effect needs them.
static bool structType(const Type& t) {return t.cls==5;}
static void checkStruct(const Type& t) {
    for(const auto& m:t.members) {
        if(structType(m))refuse("Runtime::components","Nested struct member: "+t.name+"."+m.name);
        if(!numeric(m))refuse("Runtime::components","Non-numeric struct member: "+t.name+"."+m.name);
        if(m.cls==3 || m.rows<1 || m.rows>4 || m.columns<1 || m.columns>4)
            refuse("Runtime::components","Struct member matrix not in logical-row form: "+t.name+"."+m.name);
    }
}
static size_t memberWords(const Type& m) {return size_t(m.rows)*4*elements(m);}
static size_t structWords(const Type& t) {size_t n=0;for(const auto& m:t.members)n+=memberWords(m);return n;}
Runtime::Runtime(Description description):dataOwner_(std::make_shared<Description>(std::move(description))),data_(*dataOwner_) {
    for(const auto& p:data_.parameters) {
        values_.push_back(p.value.words); versions_.push_back(1); textureVersions_.push_back(1); textures_.emplace_back(texture(p.value.type)?elements(p.value.type):0);
        if(structType(p.value.type)) try {
            checkStruct(p.value.type);
            if(p.value.words.size()!=structWords(p.value.type)*elements(p.value.type))
                refuse("Runtime::Runtime","Struct storage differs from its member layout: "+p.value.type.name);
        } catch(const Refused&) {valid_=false;}
    }
}
Runtime::Runtime(const Runtime& base,bool,bool borrow):dataOwner_(base.dataOwner_),data_(*dataOwner_),valid_(base.valid_) {
    copyValuesFrom(base,borrow);
}
void Runtime::copyValuesFrom(const Runtime& base,bool borrow) {
    const size_t n=base.values_.size();
    if(borrow_!=borrow) {dropTextures(); borrow_=borrow;}
    const auto takeTextures=[&](size_t p) {
        const auto& from=base.textures_[p]; auto& to=textures_[p];
        if(!borrow) {to=from;return;}
        to.resize(from.size());
        for(size_t i=0;i<from.size();++i) to[i]=borrowed(from[i].get());
    };
    if(values_.size()!=n || versions_.size()!=n || textures_.size()!=n || textureVersions_.size()!=n) {
        values_=base.values_; versions_=base.versions_; textures_.resize(n); for(size_t p=0;p<n;++p) takeTextures(p); textureVersions_=base.textureVersions_;
    } else {
        // An instance that is used again (BF2_DX_CTXLIVE) takes only what differs. A version is the number of one write on the clock of the shared effect: the same version is the same value,
        // unless this instance wrote it itself (versions after logFloor_ are its own numbers).
        for(size_t p=0;p<n;++p) if(versions_[p]!=base.versions_[p] || versions_[p]>logFloor_) {
            values_[p]=base.values_[p]; versions_[p]=base.versions_[p];
        }
        for(size_t p=0;p<n;++p) if(textureVersions_[p]!=base.textureVersions_[p] || textureVersions_[p]>textureStart_) {
            takeTextures(p); textureVersions_[p]=base.textureVersions_[p];
        }
    }
    clock_=base.clock_; logFloor_=clock_; textureClock_=textureStart_=base.textureClock_;
}
void Runtime::dropTextures() {
    for(size_t p=0;p<textures_.size();++p) for(auto& texture:textures_[p]) if(texture) {texture.reset();textureVersions_[p]=0;}   // 0: the next copy takes them again
}
void Runtime::collectWrites(Writes& out,std::shared_ptr<void> (*own)(void* texture)) const {
    out.clear(); out.base=logFloor_; out.textureBase=textureStart_;
    if(clock_!=logFloor_) for(uint32_t p=0;p<versions_.size();++p) if(versions_[p]>logFloor_) {
        const Words& w=values_[p];
        out.values.push_back({p,uint32_t(out.words.size()),uint32_t(w.size())});
        out.words.insert(out.words.end(),w.begin(),w.end());
    }
    if(textureClock_!=textureStart_) for(uint32_t p=0;p<textureVersions_.size();++p) if(textureVersions_[p]>textureStart_) {
        out.textures.push_back({p,uint32_t(out.owners.size()),uint32_t(textures_[p].size())});
        for(const auto& t:textures_[p]) out.owners.push_back(borrow_ && t ? own(t.get()) : t);
    }
}
bool Runtime::adoptWrites(const Writes& writes) {
    bool changed=false;
    for(const auto& item:writes.values) {
        if(item.parameter>=values_.size() || versions_[item.parameter]>writes.base) continue;
        Words& w=values_[item.parameter];
        if(w.size()!=item.count || !item.count || !std::memcmp(w.data(),writes.words.data()+item.first,item.count*4)) continue;
        std::memcpy(w.data(),writes.words.data()+item.first,item.count*4);
        noteWrite(item.parameter); changed=true;
    }
    for(const auto& item:writes.textures) {
        if(item.parameter>=textures_.size() || textureVersions_[item.parameter]>writes.textureBase || textures_[item.parameter].size()!=item.count) continue;
        for(uint32_t i=0;i<item.count;++i) {
            std::shared_ptr<void>& mine=textures_[item.parameter][i];
            if(mine==writes.owners[item.first+i]) continue;
            mine=writes.owners[item.first+i]; changed=true;
        }
        textureVersions_[item.parameter]=++textureClock_;
    }
    return changed;
}
const Value* Runtime::value(Handle h) const {
    if(h.parameter>=data_.parameters.size()) return nullptr;
    const auto& v=data_.parameters[h.parameter].value;
    if(h.element!=UINT32_MAX && !(v.type.elements && h.element<v.type.elements)) return nullptr;
    if(h.member!=UINT32_MAX) {
        // Members exist on a non-array struct or on one element of a struct array.
        if(!structType(v.type) || h.member>=v.type.members.size() || (v.type.elements && h.element==UINT32_MAX)) return nullptr;
        if(h.memberElement!=UINT32_MAX && h.memberElement>=v.type.members[h.member].elements) return nullptr;
    } else if(h.memberElement!=UINT32_MAX) return nullptr;
    return &v;
}
Runtime::Shape Runtime::viewShape(Handle h) const {
    auto* v=value(h); if(!v) return {};
    const Type& src=h.member!=UINT32_MAX?v->type.members[h.member]:v->type;
    Shape s{src.type,src.cls,src.rows,src.columns,src.elements};
    if(h.member!=UINT32_MAX?h.memberElement!=UINT32_MAX:h.element!=UINT32_MAX) s.elements=0;
    return s;
}
Type Runtime::viewType(Handle h) const {
    auto* v=value(h); if(!v) return {};
    if(h.member!=UINT32_MAX) {Type m=v->type.members[h.member];if(h.memberElement!=UINT32_MAX)m.elements=0;return m;}
    Type t=v->type; if(h.element!=UINT32_MAX) t.elements=0; return t;
}
Handle Runtime::getParameterByName(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    const auto found=nameCache_.find(name);
    if(found!=nameCache_.end()) return found->second;
    const Handle h=resolveParameterName(name);
    nameCache_.emplace(name,h);
    return h;
}
Handle Runtime::resolveParameterName(const std::string& name) const {
    // name[index] and name[index].member / name.member, as D3DX9_25 resolves them.
    auto dot=name.find('.'); std::string head=name.substr(0,dot);
    auto bracket=head.find('['); auto base=head.substr(0,bracket);
    for(uint32_t i=0;i<data_.parameters.size();++i) if(data_.parameters[i].value.type.name==base) {
        Handle h{i,UINT32_MAX};
        if(bracket!=std::string::npos) {
            if(head.back()!=']') return {};
            auto digits=head.substr(bracket+1,head.size()-bracket-2);
            if(digits.empty() || digits.find_first_not_of("0123456789")!=std::string::npos || digits.size()>9) return {};
            h=getParameterElement(h,uint32_t(std::stoul(digits))); if(!h) return {};
        }
        if(dot==std::string::npos) return h;
        auto member=name.substr(dot+1);
        // Struct-in-struct members are refused at construction (checkStruct), so a nested
        // name resolves nothing, as D3DX answers for a name the effect lacks.
        if(member.find('.')!=std::string::npos) return {};
        auto mb=member.find('[');
        Handle m=getParameterMember(h,member.substr(0,mb));
        if(mb==std::string::npos || !m) return m;
        if(member.back()!=']') return {};
        auto digits=member.substr(mb+1,member.size()-mb-2);
        if(digits.empty() || digits.find_first_not_of("0123456789")!=std::string::npos || digits.size()>9) return {};
        return getParameterElement(m,uint32_t(std::stoul(digits)));
    } return {};
}
Handle Runtime::getParameterElement(Handle h,uint32_t index) const {
    auto* v=value(h); if(!v) return {};
    if(h.member!=UINT32_MAX) {
        // An array member's element (D3DX9_25: GetParameterElement(UserData.uvMatrix, i)).
        Handle e=h; e.memberElement=index;
        return h.memberElement==UINT32_MAX && index<v->type.members[h.member].elements?e:Handle{};
    }
    return h.element==UINT32_MAX && index<v->type.elements?Handle{h.parameter,index}:Handle{};
}
Handle Runtime::getParameterMember(Handle h,uint32_t index) const {
    if(h.member!=UINT32_MAX) return {};
    Handle m{h.parameter,h.element,index,UINT32_MAX}; return value(m)?m:Handle{};
}
Handle Runtime::getParameterMember(Handle h,const std::string& name) const {
    auto* v=value(h); if(!v || h.member!=UINT32_MAX || !structType(v->type)) return {};
    for(uint32_t i=0;i<v->type.members.size();++i) if(v->type.members[i].name==name) return getParameterMember(h,i);
    return {};
}
// Storage words in D3DX's packed value order, with each component's numeric type.
// The list belongs to the calling thread and stays right until its next call: the setters ask for one per struct parameter and draw, on several threads, and took a heap block each time.
std::vector<Runtime::Component>& Runtime::components(Handle h) const {
    static thread_local std::vector<Component> result;
    result.clear();
    try {listComponents(h,result);} catch(const Refused&) {result.clear();} // The typed accessors and Set/GetValue then fail.
    return result;
}
void Runtime::listComponents(Handle h,std::vector<Component>& result) const {
    auto* v=value(h);
    if(!v) return;
    const auto& t=v->type;
    uint32_t first=h.element==UINT32_MAX?0:h.element,last=h.element==UINT32_MAX?elements(t):first+1;
    if(structType(t)) {
        checkStruct(t);
        const size_t stride=structWords(t);
        for(uint32_t e=first;e<last;++e) {
            size_t offset=e*stride;
            for(uint32_t m=0;m<t.members.size();++m) {
                const auto& mt=t.members[m];
                if(h.member==UINT32_MAX || h.member==m)
                    for(uint32_t me=0;me<elements(mt);++me) if(h.memberElement==UINT32_MAX || h.memberElement==me)
                        for(uint32_t r=0;r<mt.rows;++r) for(uint32_t c=0;c<mt.columns;++c)
                            result.push_back({offset+(me*mt.rows+r)*4+c,mt.type});
                offset+=memberWords(mt);
            }
        }
    } else {
        if(!numeric(t)) return;
        for(uint32_t e=first;e<last;++e) for(uint32_t r=0;r<t.rows;++r) for(uint32_t c=0;c<t.columns;++c)
            result.push_back({(e*t.rows+r)*4+c,t.type});
    }
    if(!result.empty() && result.back().word>=values_[h.parameter].size()) refuse("Runtime::components","Malformed numeric parameter storage");
}
static size_t parameterBytes(const Type& t) {
    if(numeric(t))return size_t(t.rows)*t.columns*4*elements(t);
    if(t.cls==5) {size_t count=0;for(const auto& member:t.members)count+=parameterBytes(member);return count*elements(t);}
    if(t.type>=Sampler && t.type<=14)return 0;
    return sizeof(void*)*elements(t);
}
bool Runtime::getParameterDesc(Handle h,ParameterDesc& desc) const {
    auto* v=value(h); if(!v) return false;
    desc.type=viewType(h);
    if(desc.type.cls==5)desc.type.rows=desc.type.columns=0;
    const bool member=h.member!=UINT32_MAX;
    desc.semantic=member?std::string():v->semantic;desc.flags=member?0:data_.parameters[h.parameter].flags;
    desc.annotations=member?0:uint32_t(data_.parameters[h.parameter].annotations.size());
    desc.bytes=uint32_t(parameterBytes(desc.type));
    return true;
}
const Value* Runtime::getAnnotation(Handle h,const std::string& name) const {
    if(!value(h) || h.member!=UINT32_MAX) return nullptr;for(const auto& v:data_.parameters[h.parameter].annotations) if(v.type.name==name) return &v;return nullptr;
}
const Value* Runtime::getAnnotation(Handle h,uint32_t index) const {
    if(!value(h) || h.member!=UINT32_MAX || index>=data_.parameters[h.parameter].annotations.size()) return nullptr;
    return &data_.parameters[h.parameter].annotations[index];
}
int Runtime::getTechniqueByName(const std::string& name) const {
    for(size_t i=0;i<data_.techniques.size();++i) if(data_.techniques[i].name==name) return int(i);return -1;
}
int Runtime::findNextValidTechnique(int previous,Callbacks& callbacks) const {
    if(previous < -1 || previous>=int(data_.techniques.size())) return -1;
    for(size_t i=size_t(previous+1);i<data_.techniques.size();++i) {
        bool valid=!data_.techniques[i].passes.empty();
        for(const auto& p:data_.techniques[i].passes) if(!callbacks.validate(p,data_)) {valid=false;break;}
        if(valid) return int(i);
    } return -1;
}
// [CHOSEN, not recovered] BF2_DX_SAMEVALUE=1|2 (off by default): a write that stores the words already there does not note a write (no new version, so the packed constants stay valid).
// Every reader of versions_/the write log asks only "did the value change since" (shader stamps, BF2_DX_CHANGELOG), see META\notes\graphics\dx12\samevalue-2026-12-23.md.
// 2 = the old behaviour (every write noted) and a count of the identical ones, printed every 200000 writes: how many packs the switch would save.
static int sameValueMode() { static const int m=[]{const char* e=std::getenv("BF2_DX_SAMEVALUE");return e?std::atoi(e):0;}(); return m; }
static void sameValueCount(bool same) {
    static std::atomic<unsigned long long> writes{0},identical{0};
    const unsigned long long n=writes.fetch_add(1)+1; if(same) identical.fetch_add(1);
    if(n==1) std::fprintf(stderr,"[SAMEVALUE check] on (mode 2: counts identical writes, every write is still noted)\n");
    if(n%200000==0) std::fprintf(stderr,"[SAMEVALUE check] %llu writes, %llu identical\n",n,identical.load());
}
// [CHOSEN, not recovered] Writes n packed words into rows of four words, `columns` of them used in each row, and answers whether one of them was another value.
// The rows of all elements of a parameter follow each other, so one pointer walks through them. Before, the place of every word was found with two 64 bit divisions:
// up to 90 clocks each on Intel processors before the 10th Core generation, where the setters took 6.7 % of the draw thread (i5-8400).
// A row that is equal is not written, as before: several threads may read it.
template<class Get> static inline bool storeRows(uint32_t* row,uint32_t columns,size_t n,Get get) {
    bool changed=false;
    size_t i=0;
    if(columns==4) for(;i+4<=n;i+=4,row+=4) {
        const uint32_t a=get(i),b=get(i+1),c=get(i+2),d=get(i+3);
        if(((row[0]^a)|(row[1]^b)|(row[2]^c)|(row[3]^d))!=0) {row[0]=a;row[1]=b;row[2]=c;row[3]=d;changed=true;}
    }
    for(;i<n;row+=4) for(uint32_t c=0;c<columns && i<n;++c,++i) {
        const uint32_t w=get(i);
        if(row[c]!=w) {row[c]=w;changed=true;}
    }
    return changed;
}
// Typed scalar/array/vector/matrix access. D3DX9_25 refuses it on a whole struct or struct
// element (only members and Set/GetValue reach struct storage).
bool Runtime::setNumeric(Handle h,uint32_t type,const void* data,size_t n) {
    if(!numeric(viewShape(h))) return false;
    // [CHOSEN, not recovered] M13: a whole or one-element numeric parameter (no struct member) writes its words without building the component list
    // (one heap allocation per setter call before). Same word order, same refusals as components().
    // 2026-12-23: on by default (it needs nothing of the pass plan); BF2_DX_NOFASTSET=1 = the old path with the component list.
    static const bool fastSet=std::getenv("BF2_DX_NOFASTSET")==nullptr;
    if(fastSet && h.member==UINT32_MAX) {
        auto* v=value(h);
        if(v && !structType(v->type) && numeric(v->type)) {
            const auto& t=v->type;
            const uint32_t first=h.element==UINT32_MAX?0:h.element,last=h.element==UINT32_MAX?elements(t):first+1;
            const size_t per=size_t(t.rows)*t.columns,count=(last-first)*per;
            if(!count || n>count || (!data && n)) return false;
            if(((size_t(last-1)*t.rows+t.rows-1)*4+t.columns-1)>=values_[h.parameter].size()) return false;
            auto* p=static_cast<const uint8_t*>(data);auto& dst=values_[h.parameter];
            const int same=sameValueMode();
            if(!same) noteWrite(h.parameter);
            uint32_t* const rows=dst.data()+size_t(first)*t.rows*4;
            const bool changed=type==t.type && type!=Bool        // Float to Float, Int to Int: the word as it is, no trip through double (a Bool is made 0 or 1)
                ?storeRows(rows,t.columns,n,[p](size_t i){uint32_t w;std::memcpy(&w,p+i*4,4);return w;})
                :storeRows(rows,t.columns,n,[p,type,&t](size_t i){uint32_t w;std::memcpy(&w,p+i*4,4);return word(number(w,type),t.type);});
            if(same==1) {if(changed) noteWrite(h.parameter);}
            else if(same==2) {noteWrite(h.parameter);sameValueCount(!changed);}
            return true;
        }
    }
    const auto& indices=components(h);if(indices.empty() || n>indices.size() || (!data && n)) return false;
    auto* p=static_cast<const uint8_t*>(data);auto& dst=values_[h.parameter];noteWrite(h.parameter);
    for(size_t i=0;i<n;++i) {uint32_t w;std::memcpy(&w,p+i*4,4);dst[indices[i].word]=word(number(w,type),indices[i].type);}return true;
}
bool Runtime::getNumeric(Handle h,uint32_t type,void* data,size_t n) const {
    if(!numeric(viewShape(h))) return false;
    const auto& indices=components(h);if(indices.empty() || n>indices.size() || (!data && n)) return false;
    auto* p=static_cast<uint8_t*>(data);const auto& src=values_[h.parameter];
    for(size_t i=0;i<n;++i) {auto w=word(number(src[indices[i].word],indices[i].type),type);std::memcpy(p+i*4,&w,4);}return true;
}
bool Runtime::setFloat(Handle h,float v) {return setNumeric(h,Float,&v,1);}
bool Runtime::getFloat(Handle h,float& v) const {return getNumeric(h,Float,&v,1);}
bool Runtime::setInt(Handle h,int32_t v) {return setNumeric(h,Int,&v,1);}
bool Runtime::getInt(Handle h,int32_t& v) const {return getNumeric(h,Int,&v,1);}
bool Runtime::setBool(Handle h,bool v) {int32_t i=v;return setNumeric(h,Bool,&i,1);}
bool Runtime::getBool(Handle h,bool& v) const {int32_t i;if(!getNumeric(h,Bool,&i,1))return false;v=i!=0;return true;}
bool Runtime::setFloatArray(Handle h,const float* p,size_t n) {return setNumeric(h,Float,p,n);}
bool Runtime::getFloatArray(Handle h,float* p,size_t n) const {return getNumeric(h,Float,p,n);}
bool Runtime::floatParameterFits(uint32_t parameter) const {
    if(parameter>=data_.parameters.size() || parameter>=values_.size()) return false;
    const auto& t=data_.parameters[parameter].value.type;
    return !structType(t) && numeric(t) && t.type==Float;
}
bool Runtime::setFloatsDirect(uint32_t parameter,const float* data,size_t n) {
    if(!data || !n || !floatParameterFits(parameter)) return false;
    const auto& t=data_.parameters[parameter].value.type;
    const size_t per=size_t(t.rows)*t.columns,count=size_t(elements(t))*per;
    auto& dst=values_[parameter];
    if(!per || n>count || ((size_t(elements(t)-1)*t.rows+t.rows-1)*4+t.columns-1)>=dst.size()) return false;
    const int same=sameValueMode();
    if(!same) noteWrite(parameter);
    const bool changed=storeRows(dst.data(),t.columns,n,[data](size_t i){uint32_t w;std::memcpy(&w,data+i,4);return w;});
    if(same==1) {if(changed) noteWrite(parameter);}
    else if(same==2) {noteWrite(parameter);sameValueCount(!changed);}
    return true;
}
bool Runtime::setIntArray(Handle h,const int32_t* p,size_t n) {return setNumeric(h,Int,p,n);}
bool Runtime::getIntArray(Handle h,int32_t* p,size_t n) const {return getNumeric(h,Int,p,n);}
bool Runtime::setBoolArray(Handle h,const int32_t* p,size_t n) {return setNumeric(h,Bool,p,n);}
bool Runtime::getBoolArray(Handle h,int32_t* p,size_t n) const {return getNumeric(h,Bool,p,n);}
bool Runtime::setVector(Handle h,const std::array<float,4>& v) {
    auto t=viewShape(h);return value(h) && t.rows==1 && t.columns<=4 && setNumeric(h,Float,v.data(),t.columns);
}
bool Runtime::getVector(Handle h,std::array<float,4>& v) const {
    auto t=viewShape(h);if(!value(h) || t.rows!=1 || t.columns>4) return false;v={};return getNumeric(h,Float,v.data(),t.columns);
}
// [CHOSEN, not recovered] The packed copy of a vector or matrix array lives on the stack up to 64 floats (one matrix, one vector, a few of them) and in one heap block above:
// the std::vector that grew by push_back made about 8 heap blocks for one SetMatrix.
namespace { struct PackBuf { float small[64]; std::vector<float> big; float* data; size_t size; explicit PackBuf(size_t n):size(n){ if(n<=64) data=small; else {big.resize(n); data=big.data();} } }; }
bool Runtime::setVectorArray(Handle h,const float* p,size_t n) {
    auto t=viewShape(h);if(!value(h) || !p || !numeric(t) || t.rows!=1 || t.columns>4 || n>elements(t))return false;
    PackBuf packed(n*t.columns);size_t at=0;for(size_t i=0;i<n;++i)for(uint32_t c=0;c<t.columns;++c)packed.data[at++]=p[i*4+c];
    return setNumeric(h,Float,packed.data,packed.size);
}
bool Runtime::getVectorArray(Handle h,float* p,size_t n) const {
    auto t=viewShape(h);if(!value(h) || !p || !numeric(t) || t.rows!=1 || t.columns>4 || n>elements(t))return false;
    PackBuf packed(n*t.columns);if(!getNumeric(h,Float,packed.data,packed.size))return false;
    std::fill(p,p+n*4,0);for(size_t i=0;i<n;++i)for(uint32_t c=0;c<t.columns;++c)p[i*4+c]=packed.data[i*t.columns+c];return true;
}
bool Runtime::setMatrix(Handle h,const float* m,bool transpose) {return setMatrixArray(h,m,1,transpose);}
bool Runtime::getMatrix(Handle h,float* m,bool transpose) const {return getMatrixArray(h,m,1,transpose);}
bool Runtime::setMatrixArray(Handle h,const float* m,size_t n,bool transpose) {
    auto t=viewShape(h);if(!value(h) || !m || !numeric(t) || t.cls<2 || t.rows>4 || t.columns>4) return false;
    if(n>elements(t)) return false;
    PackBuf packed(n*t.rows*t.columns);size_t at=0;for(size_t e=0;e<n;++e) for(uint32_t r=0;r<t.rows;++r) for(uint32_t c=0;c<t.columns;++c)
        packed.data[at++]=m[e*16+(transpose?c*4+r:r*4+c)];
    return setNumeric(h,Float,packed.data,packed.size);
}
bool Runtime::getMatrixArray(Handle h,float* m,size_t n,bool transpose) const {
    auto t=viewShape(h);if(!value(h) || !m || !numeric(t) || t.cls<2 || t.rows>4 || t.columns>4) return false;
    if(n>elements(t)) return false;
    PackBuf packed(n*t.rows*t.columns);if(!getNumeric(h,Float,packed.data,packed.size))return false;
    std::fill(m,m+n*16,0);size_t i=0;
    for(size_t e=0;e<n;++e) for(uint32_t r=0;r<t.rows;++r) for(uint32_t c=0;c<t.columns;++c)
        m[e*16+(transpose?c*4+r:r*4+c)]=packed.data[i++];return true;
}
// A whole struct parameter (the lights of the mesh shaders) from packed values: a row at a time, without the list of words. False: not such a call, the general way answers.
bool Runtime::setStruct(Handle h,const void* data,size_t bytes) {
    if(!valid_ || !data || h.member!=UINT32_MAX || h.element!=UINT32_MAX) return false;   // valid_: the constructor checked the layout of every struct
    const auto* v=value(h);
    if(!v || !structType(v->type)) return false;
    const auto& members=v->type.members;
    const uint32_t count=elements(v->type);
    size_t packed=0;
    for(const auto& m:members) packed+=size_t(m.rows)*m.columns*elements(m);
    if(!packed || bytes<packed*count*4) return false;
    auto& words=values_[h.parameter];
    if(words.size()!=structWords(v->type)*count) return false;
    const bool always=sameValueMode()!=1;
    bool changed=false;
    if(always) noteWrite(h.parameter);
    const uint8_t* from=static_cast<const uint8_t*>(data);uint32_t* to=words.data();
    for(uint32_t e=0;e<count;++e) for(const auto& m:members) {
        const uint32_t rows=m.rows*elements(m);
        const size_t size=size_t(m.columns)*4;
        for(uint32_t r=0;r<rows;++r,to+=4,from+=size) {
            if(m.type==Bool) {
                for(uint32_t c=0;c<m.columns;++c) {uint32_t w;std::memcpy(&w,from+c*4,4);w=w!=0;if(to[c]!=w) {to[c]=w;changed=true;}}
            } else if(std::memcmp(to,from,size)!=0) {std::memcpy(to,from,size);changed=true;}
        }
    }
    if(!always && changed) noteWrite(h.parameter);
    return true;
}
bool Runtime::setValue(Handle h,const void* data,size_t bytes) {
    if(setStruct(h,data,bytes)) return true;
    const auto& indices=components(h);if(indices.empty() || !data || bytes<indices.size()*4)return false;
    auto& dst=values_[h.parameter];
    const bool always=sameValueMode()!=1;
    bool changed=false;
    if(always) noteWrite(h.parameter);
    for(size_t i=0;i<indices.size();++i) {
        uint32_t w;std::memcpy(&w,static_cast<const uint8_t*>(data)+i*4,4);
        const uint32_t nw=indices[i].type==Bool?uint32_t(w!=0):w;
        if(dst[indices[i].word]!=nw) {dst[indices[i].word]=nw;changed=true;}
    }
    if(!always && changed) noteWrite(h.parameter);
    return true;
}
bool Runtime::getValue(Handle h,void* data,size_t bytes) const {
    const auto& indices=components(h);if(indices.empty() || !data || bytes<indices.size()*4)return false;
    for(size_t i=0;i<indices.size();++i)std::memcpy(static_cast<uint8_t*>(data)+i*4,&values_[h.parameter][indices[i].word],4);return true;
}
bool Runtime::setTexture(Handle h,std::shared_ptr<void> ptr) {
    auto* v=value(h);if(!v || !texture(v->type))return false;textures_[h.parameter][h.element==UINT32_MAX?0:h.element]=std::move(ptr);textureVersions_[h.parameter]=++textureClock_;return true;
}
bool Runtime::getTexture(Handle h,std::shared_ptr<void>& ptr) const {
    auto* v=value(h);if(!v || !texture(v->type))return false;ptr=textures_[h.parameter][h.element==UINT32_MAX?0:h.element];return true;
}

bool Runtime::getTextureRaw(Handle h,void*& ptr) const {
    auto* v=value(h);if(!v || !texture(v->type))return false;ptr=textures_[h.parameter][h.element==UINT32_MAX?0:h.element].get();return true;
}

static void markKnown(uint32_t set,size_t first,size_t extent,Registers& regs);
static void store(uint32_t set,size_t dst,double n,Registers& regs);
// [CHOSEN, not recovered] HLSL SM2/SM3 struct constants (D3DX9_25 oracle, matrix-oracle.c): each
// member starts a register; per member element a vector/scalar takes one register, a
// column-major matrix (CTAB class 3) one register per column holding that column's rows, a
// row_major matrix (class 2) one register per row; elements follow each other, and the CTAB
// register count trims unused trailing registers (D3DX uploads only those).
static void putStructBinding(const Binding& binding,const Value& v,const Words& words,Registers& regs) {
    const auto& t=binding.type;
    if(binding.set!=2) refuse("Runtime::mapConstants","Struct CTAB binding outside the float registers: "+t.name);
    if(v.type.members.size()!=t.members.size()) refuse("Runtime::mapConstants","Struct parameter/CTAB member mismatch: "+t.name);
    checkStruct(v.type);
    for(size_t m=0;m<t.members.size();++m) {
        const auto& c=t.members[m]; const auto& p=v.type.members[m];
        if(c.name!=p.name || c.cls>3 || c.rows!=p.rows || c.columns!=p.columns || std::max(1u,c.elements)!=elements(p))
            refuse("Runtime::mapConstants","Struct CTAB member layout: "+t.name+"."+c.name);
    }
    const size_t first=binding.index,extent=binding.count,stride=structWords(v.type);
    markKnown(binding.set,first*4,extent*4,regs);
    size_t reg=first;
    for(uint32_t e=0;e<elements(t) && reg<first+extent;++e) {
        size_t offset=e*stride;
        for(size_t m=0;m<t.members.size() && reg<first+extent;++m) {
            const auto& mt=v.type.members[m];
            const bool columns=t.members[m].cls==3; // registers are columns; otherwise rows
            const uint32_t vectors=columns?mt.columns:mt.rows,width=columns?mt.rows:mt.columns;
            for(uint32_t me=0;me<elements(mt);++me) for(uint32_t j=0;j<vectors && reg<first+extent;++j,++reg)
                for(uint32_t k=0;k<width;++k) {
                    const size_t src=offset+(me*mt.rows+(columns?k:j))*4+(columns?j:k);
                    if(src>=words.size()) refuse("Runtime::mapConstants","Struct storage shorter than its CTAB: "+t.name);
                    store(binding.set,reg*4+k,number(words[src],mt.type),regs);
                }
            offset+=memberWords(mt);
        }
    }
}
static void markKnown(uint32_t set,size_t first,size_t extent,Registers& regs) {
    if(first+extent>65536) refuse("Runtime::mapConstants","Register bound exceeded");
    auto mark=[&](auto& r,auto& known) {r.resize(std::max(r.size(),first+extent));known.resize(r.size());std::fill(known.begin()+first,known.begin()+first+extent,1);};
    if(set==2) mark(regs.f,regs.knownF); else if(set==1) mark(regs.i,regs.knownI); else if(set==0) mark(regs.b,regs.knownB);
    else refuse("Runtime::mapConstants","Unknown register set");
}
static void store(uint32_t set,size_t dst,double n,Registers& regs) {
    if(set==2) regs.f[dst]=float(n); else if(set==1) regs.i[dst]=integer(n); else regs.b[dst]=n!=0;
}
static void putBinding(const Binding& binding,const Value& v,const Words& words,Registers& regs) {
    const auto& t=binding.type;
    if(structType(v.type) && structType(t)) return putStructBinding(binding,v,words,regs);
    if(!numeric(v.type) || !numeric(t)) refuse("Runtime::mapConstants","Non-numeric CTAB binding: "+t.name);
    bool columns=t.cls==3;
    uint32_t vectors=(t.cls==2 || t.cls==3)?(columns?t.columns:t.rows):t.rows;
    uint32_t width=columns?t.rows:t.columns;
    size_t first=binding.set==0?binding.index:size_t(binding.index)*4;
    size_t extent=binding.set==0?binding.count:size_t(binding.count)*4;
    if(first+extent>65536) refuse("Runtime::mapConstants","Register bound exceeded");
    if(binding.set==2) {regs.f.resize(std::max(regs.f.size(),first+extent));regs.knownF.resize(regs.f.size());std::fill(regs.knownF.begin()+first,regs.knownF.begin()+first+extent,1);}
    else if(binding.set==1) {regs.i.resize(std::max(regs.i.size(),first+extent));regs.knownI.resize(regs.i.size());std::fill(regs.knownI.begin()+first,regs.knownI.begin()+first+extent,1);}
    else if(binding.set==0) {regs.b.resize(std::max(regs.b.size(),first+extent));regs.knownB.resize(regs.b.size());std::fill(regs.knownB.begin()+first,regs.knownB.begin()+first+extent,1);}
    else refuse("Runtime::mapConstants","Unknown register set");
    for(uint32_t e=0;e<elements(t);++e) for(uint32_t r=0;r<vectors;++r) for(uint32_t c=0;c<width;++c) {
        size_t dst=first+(binding.set==0?(e*vectors+r)*width+c:(e*vectors+r)*4+c);
        size_t src=(e*v.type.rows+(columns?c:r))*4+(columns?r:c);
        if(dst>=first+extent) continue;
        if(src>=words.size()) refuse("Runtime::mapConstants","Parameter/CTAB shape mismatch: "+t.name);
        double n=number(words[src],v.type.type);
        if(binding.set==2) regs.f[dst]=float(n);else if(binding.set==1)regs.i[dst]=integer(n);else regs.b[dst]=n!=0;
    }
}
const std::vector<Handle>& Runtime::handlesOf(const Shader& shader) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    auto it=bindingHandles_.find(&shader);
    if(it!=bindingHandles_.end()) return it->second;
    std::vector<Handle> handles;handles.reserve(shader.bindings.size());
    for(const auto& b:shader.bindings) handles.push_back(getParameterByName(b.type.name));
    return bindingHandles_.emplace(&shader,std::move(handles)).first->second;
}
uint64_t Runtime::constantsStamp(const Shader& shader) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    uint64_t stamp=1;
    const auto& handles=handlesOf(shader);
    for(size_t bi=0;bi<handles.size();++bi) if(shader.bindings[bi].set!=3 && handles[bi] && versions_[handles[bi].parameter]>stamp) stamp=versions_[handles[bi].parameter];
    if(!shader.preshader.instructions.empty()) {
        auto cached=programHandles_.find(&shader.preshader);
        if(cached==programHandles_.end()) {
            std::vector<Handle> inputs;inputs.reserve(shader.preshader.bindings.size());
            for(const auto& b:shader.preshader.bindings) inputs.push_back(getParameterByName(b.type.name));
            cached=programHandles_.emplace(&shader.preshader,std::move(inputs)).first;
        }
        for(const Handle& h:cached->second) if(h && versions_[h.parameter]>stamp) stamp=versions_[h.parameter];
    }
    return stamp;
}
// The runs of one struct binding, register by register as putStructBinding stores them. False: a shape it would refuse.
bool Runtime::planStruct(const Binding& binding,const Value& v,uint32_t parameter,size_t wordCount,CopyPlan& plan) {
    const auto& t=binding.type;
    if(v.type.members.size()!=t.members.size()) return false;
    try {checkStruct(v.type);} catch(const Refused&) {return false;}
    for(size_t m=0;m<t.members.size();++m) {
        const auto& c=t.members[m];const auto& p=v.type.members[m];
        if(c.name!=p.name || c.cls>3 || c.rows!=p.rows || c.columns!=p.columns || std::max(1u,c.elements)!=elements(p)) return false;
    }
    const size_t first=binding.index,end=first+binding.count,stride=structWords(v.type);
    if(end>65536/4) return false;
    if(plan.image.size()<end*4){plan.image.resize(end*4,0.0f);plan.known.resize(end*4,0);}
    std::fill(plan.known.begin()+first*4,plan.known.begin()+end*4,uint8_t(1));
    size_t reg=first;
    for(uint32_t e=0;e<elements(t) && reg<end;++e) {
        size_t offset=e*stride;
        for(size_t m=0;m<t.members.size() && reg<end;++m) {
            const auto& mt=v.type.members[m];
            const bool columns=t.members[m].cls==3;
            const uint32_t vectors=columns?mt.columns:mt.rows,width=columns?mt.rows:mt.columns;
            for(uint32_t me=0;me<elements(mt);++me) for(uint32_t j=0;j<vectors && reg<end;++j,++reg) for(uint32_t k=0;k<width;++k) {
                const size_t src=offset+(me*mt.rows+(columns?k:j))*4+(columns?j:k),dst=reg*4+k;
                if(src>=wordCount) return false;
                if(!plan.runs.empty()) {
                    CopyRun& last=plan.runs.back();
                    if(last.parameter==parameter && last.set==2 && last.type==mt.type && last.source+last.count==src && last.target+last.count==dst){++last.count;continue;}
                }
                plan.runs.push_back({parameter,uint32_t(src),uint32_t(dst),1,2,uint32_t(mt.type)});
            }
            offset+=memberWords(mt);
        }
    }
    return true;
}
// Whether the plan puts every word of its parameters where the generic conversion puts it: both run once on values that are different in every word.
bool Runtime::planProven(const Shader& shader,const CopyPlan& plan) const try {
    const auto& handles=handlesOf(shader);
    Registers generic;
    std::unordered_map<uint32_t,Words> patterns;
    for(size_t bi=0;bi<shader.bindings.size();++bi) if(shader.bindings[bi].set!=3) {
        const uint32_t parameter=handles[bi].parameter;
        auto found=patterns.find(parameter);
        if(found==patterns.end()) {
            // The same bits for every type: a small float, whose word is also a valid integer.
            Words words(values_[parameter].size());
            for(size_t i=0;i<words.size();++i) words[i]=bits<uint32_t>(1.0f+float((bi*4099+i)&0xFFFFF)*0.0625f);
            found=patterns.emplace(parameter,std::move(words)).first;
        }
        putBinding(shader.bindings[bi],*value(handles[bi]),found->second,generic);
    }
    std::vector<float> f(plan.image.size(),0.0f);
    for(const CopyRun& run:plan.runs) if(run.set==2) {
        const Words& words=patterns.at(run.parameter);
        for(uint32_t k=0;k<run.count;++k) f.at(run.target+k)=float(number(words.at(run.source+k),run.type));
    }
    generic.f.resize(std::max(generic.f.size(),f.size()),0.0f);generic.knownF.resize(generic.f.size(),0);f.resize(generic.f.size(),0.0f);
    // The static constants of the shader are in neither: they are written after the runs in both ways, and the plan has them marked as known.
    std::vector<uint8_t> known=plan.known;known.resize(generic.f.size(),0);
    for(const auto& s:plan.statics) if(s.first<known.size() && !generic.knownF[s.first]) known[s.first]=0;
    return std::memcmp(f.data(),generic.f.data(),f.size()*sizeof(float))==0 && known==generic.knownF;
} catch(const std::exception&) {return false;}
// For BF2_DX_DRAWRUN: which value of a setter call ends up in each storage word of a parameter. `rows`: the setter brings 16 floats per matrix or 4 per vector of an array
// (SetMatrix, SetMatrixArray, SetVectorArray); otherwise the values are packed (SetFloatArray, SetVector, SetValue). 0xFFFF: no setter writes the word.
bool Runtime::setterIndices(uint32_t parameter,bool rows,std::vector<uint16_t>& out) const {
    out.clear();
    if(parameter>=data_.parameters.size() || parameter>=values_.size()) return false;
    const auto& t=data_.parameters[parameter].value.type;
    Handle h;h.parameter=parameter;
    if(rows && (structType(t) || !numeric(t) || t.columns>4 || !t.columns || !t.rows || t.rows>4)) return false;
    const auto list=components(h);
    if(list.empty() || list.size()>=0xFFFF || values_[parameter].size()>=0xFFFF) return false;
    out.assign(values_[parameter].size(),uint16_t(0xFFFF));
    const bool matrix=t.cls==2 || t.cls==3;
    const size_t per=rows?size_t(t.rows)*t.columns:0;
    for(size_t i=0;i<list.size();++i) {
        size_t from=i;
        if(rows) from=matrix?i/per*16+i%per/t.columns*4+i%per%t.columns:i/per*4+i%per;
        if(from>=0xFFFF) return false;
        out[list[i].word]=uint16_t(from);
    }
    return true;
}
const Runtime::CopyPlan& Runtime::copyPlanOf(const Shader& shader) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    auto found=copyPlans_.find(&shader);
    if(found!=copyPlans_.end()) return found->second;
    // [CHOSEN, not recovered] BF2_DX_STRUCTPLAN=1 (off by default): a struct constant (the lights of the mesh shaders) gets copy runs too. Without it one struct sends the whole shader
    // down the generic conversion at every commit that changed a value. Each plan with a struct is compared once with the generic conversion before it is used (planProven).
    static const bool structPlan=[]{const char* e=std::getenv("BF2_DX_STRUCTPLAN");return e && std::atoi(e)>0;}();
    bool structs=false;
    CopyPlan plan;plan.valid=shader.preshader.instructions.empty();
    const auto& handles=handlesOf(shader);
    auto grow=[&](uint32_t set,size_t size) {
        if(set==2 && plan.image.size()<size){plan.image.resize(size,0.0f);plan.known.resize(size,0);}
        else if(set==1 && plan.imageI.size()<size){plan.imageI.resize(size,0);plan.knownI.resize(size,0);}
        else if(set==0 && plan.imageB.size()<size){plan.imageB.resize(size,0);plan.knownB.resize(size,0);}
    };
    for(size_t bi=0;plan.valid && bi<shader.bindings.size();++bi) if(shader.bindings[bi].set!=3) {
        const auto& b=shader.bindings[bi];const auto& t=b.type;
        const Handle h=handles[bi];
        if(!h || b.set>2){plan.valid=false;break;}
        const Value& v=*value(h);const Words& words=values_[h.parameter];
        if(structPlan && structType(v.type) && structType(t)) {plan.valid=b.set==2 && planStruct(b,v,h.parameter,words.size(),plan);structs=true;continue;}
        if(structType(v.type) || structType(t) || !numeric(v.type) || !numeric(t)){plan.valid=false;break;}
        const bool columns=t.cls==3;
        const uint32_t vectors=(t.cls==2 || t.cls==3)?(columns?t.columns:t.rows):t.rows;
        const uint32_t width=columns?t.rows:t.columns;
        const size_t first=b.set==0?b.index:size_t(b.index)*4,extent=b.set==0?b.count:size_t(b.count)*4;
        if(first+extent>65536){plan.valid=false;break;}
        grow(b.set,first+extent);
        std::vector<uint8_t>& known=b.set==2?plan.known:b.set==1?plan.knownI:plan.knownB;
        std::fill(known.begin()+first,known.begin()+first+extent,1);
        for(uint32_t e=0;e<elements(t) && plan.valid;++e) for(uint32_t r=0;r<vectors && plan.valid;++r) for(uint32_t c=0;c<width;++c) {
            const size_t dst=first+(b.set==0?(size_t(e)*vectors+r)*width+c:(size_t(e)*vectors+r)*4+c);
            const size_t src=(size_t(e)*v.type.rows+(columns?c:r))*4+(columns?r:c);
            if(dst>=first+extent) continue;
            if(src>=words.size()){plan.valid=false;break;}
            if(!plan.runs.empty()) {
                CopyRun& last=plan.runs.back();
                if(last.parameter==h.parameter && last.set==b.set && last.type==v.type.type && last.source+last.count==src && last.target+last.count==dst){++last.count;continue;}
            }
            plan.runs.push_back({h.parameter,uint32_t(src),uint32_t(dst),1,b.set,uint32_t(v.type.type)});
        }
    }
    for(size_t ci=0;plan.valid && ci<shader.constants.size();++ci) {
        const auto& c=shader.constants[ci];
        const auto kind=c.value.type.type;
        const size_t index=kind==Bool?c.id:size_t(c.id)*4;
        if(index>65536 || c.value.words.size()<(kind==Bool?1u:4u)){plan.valid=false;break;}
        if(kind==Float){grow(2,index+4);for(size_t i=0;i<4;++i){plan.known[index+i]=1;plan.statics.push_back({uint32_t(index+i),bits<float>(c.value.words[i])});}}
        else if(kind==Int){grow(1,index+4);for(size_t i=0;i<4;++i){plan.knownI[index+i]=1;plan.staticsI.push_back({uint32_t(index+i),bits<int32_t>(c.value.words[i])});}}
        else {grow(0,index+1);plan.knownB[index]=1;plan.staticsB.push_back({uint32_t(index),uint8_t(c.value.words[0]!=0)});}
    }
    if(plan.valid && structs && !planProven(shader,plan)) {
        plan.valid=false;
        std::fprintf(stderr,"[STRUCTPLAN] shader object %u: the copy plan and the generic conversion differ, the generic conversion stays\n",unsigned(shader.object));
    }
    return copyPlans_.emplace(&shader,std::move(plan)).first->second;
}
Registers Runtime::mapConstants(const Shader& shader) const {
    Registers regs;mapConstantsInto(shader,regs);return regs;
}
void Runtime::mapConstantsInto(const Shader& shader,Registers& regs) const {
    regs.f.clear();regs.i.clear();regs.b.clear();regs.knownF.clear();regs.knownI.clear();regs.knownB.clear();
    static const bool noPlan=std::getenv("BF2_DX_NOCOPYPLAN")!=nullptr;
    if(!noPlan) {
        const CopyPlan& plan=copyPlanOf(shader);
        if(plan.valid) {
            regs.f=plan.image;regs.knownF=plan.known;
            regs.i=plan.imageI;regs.knownI=plan.knownI;
            regs.b.assign(plan.imageB.begin(),plan.imageB.end());regs.knownB=plan.knownB;
            for(const CopyRun& run:plan.runs) {
                const uint32_t* words=&values_[run.parameter][run.source];
                {   // [TEMP denorm] BF2_DX_DENORMLOG=1: a float parameter that holds a denormal (integer bits) is named once. RETIRE-WHEN trunk/leaf constants are understood
                    static const bool log=std::getenv("BF2_DX_DENORMLOG")!=nullptr;
                    static std::set<uint32_t> seen;
                    if(log && run.type==Float) for(uint32_t k=0;k<run.count;++k) {
                        const uint32_t w=words[k];
                        if(w && !(w&0x7F800000u) && seen.insert(run.parameter).second)
                            std::fprintf(stderr,"[TEMP denorm] parameter '%s' word %u = 0x%08X (%g) in a Float parameter, shader stage %u\n",data_.parameters[run.parameter].value.type.name.c_str(),run.source+k,w,double(bits<float>(w)),unsigned(shader.stage));
                    }
                }
                if(run.set==2 && run.type==Float) std::memcpy(&regs.f[run.target],words,size_t(run.count)*4);
                else for(uint32_t k=0;k<run.count;++k) {
                    const double n=number(words[k],run.type);
                    if(run.set==2) regs.f[run.target+k]=float(n);
                    else if(run.set==1) regs.i[run.target+k]=integer(n);
                    else regs.b[run.target+k]=n!=0;
                }
            }
            for(const auto& s:plan.statics) regs.f[s.first]=s.second;
            for(const auto& s:plan.staticsI) regs.i[s.first]=s.second;
            for(const auto& s:plan.staticsB) regs.b[s.first]=s.second!=0;
            return;
        }
    }
    const auto& handles=handlesOf(shader);
    for(size_t bi=0;bi<shader.bindings.size();++bi) if(shader.bindings[bi].set!=3) {
        const auto& b=shader.bindings[bi];
        const Handle h=handles[bi];if(!h)refuse("Runtime::mapConstants","Unknown parameter: "+b.type.name);
        putBinding(b,*value(h),values_[h.parameter],regs);
    }
    if(!shader.preshader.instructions.empty()) {
        regs.f=evaluate(shader.preshader,std::move(regs.f));regs.knownF.resize(regs.f.size());
        for(const auto& inst:shader.preshader.instructions) {
            const auto& op=inst.operands.back();if(op.kind==1)std::fill(regs.knownF.begin()+op.index,regs.knownF.begin()+op.index+inst.elements,1);
        }
    }
    for(const auto& c:shader.constants) {
        auto kind=c.value.type.type;size_t index=kind==Bool?c.id:size_t(c.id)*4;
        if(index>65536)refuse("Runtime::mapConstants","Constant bound exceeded");
        if(kind==Float) {regs.f.resize(std::max(regs.f.size(),index+4));regs.knownF.resize(regs.f.size());for(size_t i=0;i<4;++i){regs.f[index+i]=bits<float>(c.value.words.at(i));regs.knownF[index+i]=1;}}
        else if(kind==Int) {regs.i.resize(std::max(regs.i.size(),index+4));regs.knownI.resize(regs.i.size());for(size_t i=0;i<4;++i){regs.i[index+i]=bits<int32_t>(c.value.words.at(i));regs.knownI[index+i]=1;}}
        else {regs.b.resize(std::max(regs.b.size(),index+1));regs.knownB.resize(regs.b.size());regs.b[index]=c.value.words.at(0)!=0;regs.knownB[index]=1;}
    }
}
Bytes Runtime::packConstants(const Shader& shader,const Registers& regs) const {
    Bytes packed;size_t alignment=1;
    for(uint32_t kind=0;kind<3;++kind)for(const auto& u:shader.uniforms)if(u.kind==kind && !u.constant) {
        size_t width=kind==2?1:16;alignment=std::max(alignment,width);
        while(packed.size()%width)packed.push_back(0);
        for(uint32_t r=0;r<u.count;++r) {
            size_t index=size_t(u.index)+r;
            if(kind==2) {
                if(index>=regs.b.size() || index>=regs.knownB.size() || !regs.knownB[index])refuse("Runtime::packConstants","G4 must supply the current device bool register");
                packed.push_back(regs.b[index]);continue;
            }
            for(uint32_t c=0;c<4;++c) {
                size_t component=index*4+c;uint32_t w=0;
                if(kind==0) {if(component>=regs.f.size() || component>=regs.knownF.size() || !regs.knownF[component])refuse("Runtime::packConstants","G4 must supply the current device float register");w=bits<uint32_t>(regs.f[component]);}
                if(kind==1) {if(component>=regs.i.size() || component>=regs.knownI.size() || !regs.knownI[component])refuse("Runtime::packConstants","G4 must supply the current device int register");w=bits<uint32_t>(regs.i[component]);}
                for(unsigned b=0;b<4;++b)packed.push_back(uint8_t(w>>(b*8)));
            }
        }
    }
    while(packed.size()%alignment)packed.push_back(0);return packed;
}

std::vector<float> Runtime::evaluate(const Program& program,std::vector<float> output) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    if(program.inputs>65536 || program.temps>65536)refuse("Runtime::evaluate","Preshader register limit");
    Registers inputs;inputs.f.resize(program.inputs*4);
    auto cached=programHandles_.find(&program);
    if(cached==programHandles_.end()) {
        std::vector<Handle> handles;handles.reserve(program.bindings.size());
        for(const auto& b:program.bindings) handles.push_back(getParameterByName(b.type.name));
        cached=programHandles_.emplace(&program,std::move(handles)).first;
    }
    for(size_t bi=0;bi<program.bindings.size();++bi) {
        const auto& b=program.bindings[bi];const Handle h=cached->second[bi];
        if(!h)refuse("Runtime::evaluate","Unknown preshader input: "+b.type.name);
        putBinding(b,*value(h),values_[h.parameter],inputs);
    }
    std::vector<double> temps(program.temps);
    // Opcode/operand enums follow MojoShader ad5dff8; upstream arithmetic is the reference.
    for(const auto& inst:program.instructions) {
        if(inst.elements<1 || inst.elements>4 || inst.operands.size()<2 || inst.operands.size()>4)
            refuse("Runtime::evaluate","Malformed preshader instruction");
        bool scalar=inst.opcode>=25;double src[3][4]{};uint32_t n=inst.elements;
        auto read=[&](const Operand& op,uint32_t lane)->double {
            size_t i=size_t(op.index)+lane;
            if(i>65536)refuse("Runtime::evaluate","Operand register bound");
            if(!op.arrays.empty()) {
                if(op.kind!=0)refuse("Runtime::evaluate","Indirect non-input operand");
                size_t base=(op.index>>4)*4+((op.index>>2)&3);
                if(base>=inputs.f.size())refuse("Runtime::evaluate","Indirect input bound");
                int32_t ix=bits<int32_t>(inputs.f[base]);
                for(auto a:op.arrays) {int64_t addr=int64_t(a)+ix;if(addr<0 || size_t(addr)>=inputs.f.size())refuse("Runtime::evaluate","Indirect array bound");ix=bits<int32_t>(inputs.f[size_t(addr)]);}
                return ix;
            }
            if(op.kind==0) {if(i>=inputs.f.size())refuse("Runtime::evaluate","Input bound");return inputs.f[i];}
            if(op.kind==1) {if(i>=output.size())output.resize(i+1);return output[i];}
            if(op.kind==2) {if(i>=program.literals.size())refuse("Runtime::evaluate","Literal bound");return bits<double>(program.literals[i]);}
            if(op.kind==3) {if(i>=temps.size())refuse("Runtime::evaluate","Temporary bound");return temps[i];}
            refuse("Runtime::evaluate","Unknown operand");
        };
        for(size_t s=0;s+1<inst.operands.size();++s) for(uint32_t j=0;j<n;++j)src[s][j]=read(inst.operands[s],scalar && s==0?0:j);
        double dst[4]{};
        for(uint32_t j=0;j<n;++j) {double a=src[0][j],b=src[1][j],c=src[2][j];
            switch(inst.opcode) {
                case 1:dst[j]=a;break;case 2:dst[j]=-a;break;case 3:dst[j]=1/a;break;
                case 4:dst[j]=a-std::floor(a);break;case 5:dst[j]=std::exp(a);break;case 6:dst[j]=std::log(a);break;
                case 7:dst[j]=1/std::sqrt(a);break;case 8:dst[j]=std::sin(a);break;case 9:dst[j]=std::cos(a);break;
                case 10:dst[j]=std::asin(a);break;case 11:dst[j]=std::acos(a);break;case 12:dst[j]=std::atan(a);break;
                case 13:case 25:dst[j]=a<b?a:b;break;case 14:case 26:dst[j]=a>b?a:b;break;
                case 15:case 27:dst[j]=a<b;break;case 16:case 28:dst[j]=a>=b;break;
                case 17:case 29:dst[j]=a+b;break;case 18:case 30:dst[j]=a*b;break;
                case 19:case 31:dst[j]=std::atan2(a,b);break;case 20:case 32:dst[j]=a/b;break;
                case 21:dst[j]=a>=0?b:c;break;
                case 22:dst[j]=a!=0?b:c;break; // MOVC: a non-zero selector picks the second operand
                case 23:case 33:for(uint32_t k=0;k<n;++k)dst[j]+=src[0][k]*src[1][k];break; // DOT (scalar form: lane 0 broadcast)
                default:refuse("Runtime::evaluate","Unsupported preshader opcode "+std::to_string(inst.opcode));
            }
        }
        const auto& target=inst.operands.back();size_t end=size_t(target.index)+n;
        if(end>65536 || !target.arrays.empty())refuse("Runtime::evaluate","Output register bound");
        if(target.kind==1) {if(output.size()<end)output.resize(end);for(uint32_t j=0;j<n;++j)output[target.index+j]=float(dst[j]);}
        else if(target.kind==3) {if(temps.size()<end)refuse("Runtime::evaluate","Temporary output bound");for(uint32_t j=0;j<n;++j)temps[target.index+j]=dst[j];}
        else refuse("Runtime::evaluate","Invalid preshader destination");
    }return output;
}
Value Runtime::evaluate(const Value& value) const {
    if(value.expression.empty()) return value;
    if(value.expressionType==1) {
        auto h=getParameterByName(value.reference);if(!h)refuse("Runtime::evaluate","Unknown state reference: "+value.reference);
        const Value& source=*this->value(h);
        Value v;v.type=source.type;v.semantic=source.semantic;v.text=source.text;v.reference=source.reference;v.expressionType=source.expressionType;
        v.expression=source.expression;v.stateIds=source.stateIds;v.states=source.states; // not the program: it is large and never read from a result
        v.words=values_[h.parameter];return v;
    }
    if(value.expressionType!=0)refuse("Runtime::evaluate","Unsupported state expression type");
    if(value.program.instructions.empty())refuse("Runtime::evaluate","Missing state expression IR");
    auto output=evaluate(value.program);
    Value v;v.type=value.type;v.semantic=value.semantic;v.text=value.text;v.reference=value.reference;v.expressionType=value.expressionType;
    v.stateIds=value.stateIds;v.states=value.states; // the copy without the expression and the program, as before
    v.words.assign(std::max<size_t>(4,output.size()),0);
    for(size_t i=0;i<output.size();++i)v.words[i]=word(output[i],value.type.type);return v;
}
const Shader* Runtime::resolveShader(uint32_t object,uint32_t depth) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    if(depth>16)refuse("Runtime::resolveShader","Selector recursion");
    if(shaderIndex_.empty()) for(size_t i=0;i<data_.shaders.size();++i) shaderIndex_.emplace(data_.shaders[i].object,i); // first record wins, as find_if did
    const auto found=shaderIndex_.find(object);
    const auto it=found==shaderIndex_.end()?data_.shaders.end():data_.shaders.begin()+std::ptrdiff_t(found->second);
    if(it==data_.shaders.end())refuse("Runtime::resolveShader","Missing shader object "+std::to_string(object));
    if(!it->selectorKind)return it->bytecode.empty() && it->msl.empty()?nullptr:&*it;
    if(it->selectorParameter>=values_.size())refuse("Runtime::resolveShader","Bad selector parameter");
    uint32_t element=it->selectorElement;
    if(it->selectorKind==1) {
        auto result=evaluate(it->preshader);if(result.empty() || !std::isfinite(result[0]) || result[0]<0 || result[0]>=values_[it->selectorParameter].size())
            refuse("Runtime::resolveShader","Shader selector out of range");element=uint32_t(result[0]);
    }
    if(element>=values_[it->selectorParameter].size())refuse("Runtime::resolveShader","Shader element out of range");
    return resolveShader(values_[it->selectorParameter][element],depth+1);
}
void Runtime::applySampler(const Value& original,uint32_t stage,uint32_t slot,Callbacks& callbacks) const {
    // Most samplers have no expression anywhere: use them in place instead of copying the value and its states per draw.
    bool plain=original.expression.empty();
    for(size_t i=0;plain && i<original.states.size();++i) plain=original.states[i].expression.empty();
    Value copy;
    if(!plain) copy=evaluate(original);
    const Value& sampler=plain?original:copy;
    if(sampler.type.type<Sampler || sampler.type.type>14)refuse("Runtime::applySampler","Non-sampler reference");
    std::shared_ptr<void> ptr;
    for(size_t i=0;i<sampler.states.size();++i) {
        if(!plain) copy.states[i]=evaluate(copy.states[i]);
        if(sampler.stateIds.at(i)==4) {
            const auto& v=sampler.states[i];Handle h;
            if(!v.reference.empty())h=getParameterByName(v.reference);
            else if(!v.words.empty() && v.words[0]<data_.objects.size())h=getParameterByName(data_.objects[v.words[0]]);
            if(h) {if(!getTexture(h,ptr))refuse("Runtime::applySampler","Texture reference has wrong type");}
            else if(!v.words.empty() && v.words[0]!=0)refuse("Runtime::applySampler","Unknown texture object");
        }
    }callbacks.sampler(stage,slot,sampler,ptr);
}
bool Runtime::applyPass(uint32_t technique,uint32_t pass,Callbacks& callbacks,const std::vector<uint8_t>* skip) const try {
    if(technique>=data_.techniques.size() || pass>=data_.techniques[technique].passes.size())return false;
    const auto& p=data_.techniques[technique].passes[pass];
    std::vector<const Shader*> shaders;
    size_t stateIndex=0;
    for(const auto& state:p.states) {
        if(skip && stateIndex<skip->size() && (*skip)[stateIndex++]) continue;
        // a state without an expression is its own value: no copy of the whole record
        Value computed;
        if(!state.value.expression.empty()) computed=evaluate(state.value);
        const Value& v=state.value.expression.empty()?state.value:computed;
        if(state.id==146 || state.id==147) {
            const Shader* shader=nullptr;
            if(v.type.cls==4 && !v.words.empty())shader=resolveShader(v.words[0]);
            else if(v.words.empty() || v.words[0]!=0)refuse("Runtime::applyPass","Invalid shader assignment");
            callbacks.shader(state.id==146?VertexShader:PixelShader,shader);if(shader)shaders.push_back(shader);
        } else if(state.id==178) applySampler(v,PixelShader,state.index,callbacks);
        else callbacks.state(state.id,state.index,v);
    }
    for(auto* shader:shaders) {
        static thread_local Registers scratch; // the register vectors keep their capacity from draw to draw
        if(!callbacks.constantsCurrent(*shader,constantsStamp(*shader))) {
            mapConstantsInto(*shader,scratch);
            callbacks.constants(*shader,scratch);
        }
        const auto& handles=handlesOf(*shader);
        for(size_t bi=0;bi<shader->bindings.size();++bi) if(shader->bindings[bi].set==3) {
            const auto& b=shader->bindings[bi];
            const Handle h=handles[bi];if(!h)refuse("Runtime::applyPass","Unknown sampler: "+b.type.name);
            applySampler(*value(h),shader->stage,b.index,callbacks);
        }
    }return true;
} catch(const Refused&) {return false;} // BeginPass/CommitChanges answer D3DERR_INVALIDCALL.
const Shader* Runtime::planShader(uint32_t object,bool& dynamic) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    dynamic=false;
    if(shaderIndex_.empty()) for(size_t i=0;i<data_.shaders.size();++i) shaderIndex_.emplace(data_.shaders[i].object,i);
    const auto found=shaderIndex_.find(object);
    if(found==shaderIndex_.end()){dynamic=true;return nullptr;}
    const Shader& s=data_.shaders[found->second];
    if(s.selectorKind){dynamic=true;return nullptr;}
    return s.bytecode.empty() && s.msl.empty()?nullptr:&s;
}
} // namespace bf2fx
#endif
