// [CHOSEN, not recovered] CPU parameter and expression execution; G4 owns the D3DX/Metal facade.
#pragma once
#include "Cache.h"
#include <array>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace bf2fx {
// A parameter, one of its elements, or one member of a struct parameter/element (D3DX9_25
// allows members of a non-array struct or of one element of a struct array), or one element
// of an array member (UserData.uvMatrix[2]).
struct Handle {
    uint32_t parameter = UINT32_MAX, element = UINT32_MAX, member = UINT32_MAX, memberElement = UINT32_MAX;
    explicit operator bool() const { return parameter!=UINT32_MAX; }
};
struct ParameterDesc {
    Type type;
    std::string semantic;
    uint32_t bytes = 0, annotations = 0, flags = 0;
};
struct Registers {
    std::vector<float> f;
    std::vector<int32_t> i;
    std::vector<uint8_t> b;
    // Set components only; G4 overlays these on device registers set by indexed pass states.
    std::vector<uint8_t> knownF,knownI,knownB;
};
class Callbacks {
public:
    virtual ~Callbacks() = default;
    // These IDs are FX2/MojoShader IDs. G4 must map them explicitly to its device states.
    virtual void state(uint32_t id,uint32_t index,const Value& value) = 0;
    virtual void shader(uint32_t stage,const Shader* shader) = 0;
    virtual void constants(const Shader& shader,const Registers& registers) = 0;
    virtual void sampler(uint32_t stage,uint32_t slot,const Value& sampler,
                         const std::shared_ptr<void>& texture) = 0;
    virtual bool validate(const Pass& pass,const Description& effect) = 0;
    // [CHOSEN, not recovered] True when the constants last delivered for `shader` were built from the same parameter values (`stamp` is
    // Runtime::constantsStamp): applyPass then skips mapConstants and constants() for it. Default: always rebuild.
    virtual bool constantsCurrent(const Shader&,uint64_t) { return false; }
};
// [CHOSEN, not recovered] Effect data outside the executable subset (malformed or unsupported
// IR; no shipped effect selects any) is refused: refuse()
// logs once (Unsupported.h) and throws Refused. The public entry points catch it and fail like
// an ordinary caller error (bad handles, sizes or technique indices return false); a refused
// construction leaves valid() false and D3DXCreateEffect fails. evaluate, mapConstants and
// packConstants may throw Refused to direct callers.
struct Refused : std::runtime_error { using std::runtime_error::runtime_error; };
class Runtime {
public:
    explicit Runtime(Description description);
    // [CHOSEN, not recovered] Q1 step 3: a twin shares the description (and its shader records, so the Shader pointers the plans keep stay valid) and starts with a copy of the
    // values, versions, clock and textures of `base`. A drawing context uses a twin so it never writes the values of the owner. Make it after setShaders (the records must not change later).
    // `borrow`: the twin keeps the plain pointers of the textures and owns none (no counted step on a counter that other threads use too). The base, or a snapshot of it, must keep them alive.
    Runtime(const Runtime& base, bool twin, bool borrow = false);
    void copyValuesFrom(const Runtime& base, bool borrow = false);   // values, versions, clock, textures (the description is the same)
    bool borrows() const { return borrow_; }
    static std::shared_ptr<void> borrowed(void* texture) { return std::shared_ptr<void>(std::shared_ptr<void>(), texture); }
    // [CHOSEN, not recovered] BF2_DX_CTXEFFECT: what a twin wrote since copyValuesFrom goes back to its base. collectWrites copies those values out (any thread that owns the twin);
    // adoptWrites takes a value only when the base itself did not write that parameter after the copy (a later write of the base is later in the order of the frame). True: something changed.
    struct Writes {
        uint64_t base = 0, textureBase = 0;                       // the clocks of the base when the twin was made
        struct Item { uint32_t parameter, first, count; };
        std::vector<Item> values, textures;                       // ranges of `words` and `owners`
        std::vector<uint32_t> words;
        std::vector<std::shared_ptr<void>> owners;
        bool empty() const { return values.empty() && textures.empty(); }
        void clear() { values.clear(); textures.clear(); words.clear(); owners.clear(); }
    };
    // `own` makes an owner of a plain pointer; needed when the twin borrows its textures.
    void collectWrites(Writes& out, std::shared_ptr<void> (*own)(void* texture) = nullptr) const;
    bool adoptWrites(const Writes& writes);
    void dropTextures();   // a twin that waits for its next use holds no texture alive
    bool valid() const { return valid_; }
    const Description& description() const { return data_; }
    // Native deferred builds: the shader records arrive after construction (same objects).
    void setShaders(std::vector<Shader> shaders) { data_.shaders = std::move(shaders); }
    Handle getParameterByName(const std::string& name) const;
    Handle getParameterElement(Handle parameter,uint32_t index) const;
    // Struct members: D3DX's GetParameter/GetParameterByName with a struct parent handle.
    Handle getParameterMember(Handle parent,uint32_t index) const;
    Handle getParameterMember(Handle parent,const std::string& name) const;
    // The type number of what the handle names, 0 for none. getParameterDesc copies the whole type with its member names.
    uint32_t typeOf(Handle h) const {return viewShape(h).type;}
    bool getParameterDesc(Handle parameter,ParameterDesc& desc) const;
    const Value* getAnnotation(Handle parameter,const std::string& name) const;
    const Value* getAnnotation(Handle parameter,uint32_t index) const;
    int getTechniqueByName(const std::string& name) const;
    int findNextValidTechnique(int previous,Callbacks& callbacks) const;
    bool setFloat(Handle,float); bool getFloat(Handle,float&) const;
    bool setInt(Handle,int32_t); bool getInt(Handle,int32_t&) const;
    bool setBool(Handle,bool); bool getBool(Handle,bool&) const;
    bool setFloatArray(Handle,const float*,size_t); bool getFloatArray(Handle,float*,size_t) const;
    // [CHOSEN, not recovered] BF2_DX_RADIRECT (Platform/Gfx11/FastParams.h): a whole float parameter (scalar, vector, or an array of them) takes `n` floats in the order of
    // setFloatArray with no handle, shape or type conversion work. floatParameterFits says whether a parameter can be written this way; setFloatsDirect writes the words
    // exactly as setNumeric does for a Float parameter and bumps the version. False (nothing written) when it does not fit.
    bool floatParameterFits(uint32_t parameter) const;
    bool setFloatsDirect(uint32_t parameter,const float* data,size_t n);
    bool setIntArray(Handle,const int32_t*,size_t); bool getIntArray(Handle,int32_t*,size_t) const;
    bool setBoolArray(Handle,const int32_t*,size_t); bool getBoolArray(Handle,int32_t*,size_t) const;
    bool setVector(Handle,const std::array<float,4>&); bool getVector(Handle,std::array<float,4>&) const;
    bool setVectorArray(Handle,const float*,size_t); bool getVectorArray(Handle,float*,size_t) const;
    // Matrices at the API are D3DX row-major 4x4. Parameter dimensions select the used subset.
    bool setMatrix(Handle,const float*,bool transpose=false); bool getMatrix(Handle,float*,bool transpose=false) const;
    bool setMatrixArray(Handle,const float*,size_t,bool transpose=false);
    bool getMatrixArray(Handle,float*,size_t,bool transpose=false) const;
    bool setValue(Handle,const void*,size_t); bool getValue(Handle,void*,size_t) const;
    // Set/GetValue follow D3DX9_25: at least the parameter's packed bytes, exactly those copied;
    // structs use D3DX's packed member layout (a float3 is 12 bytes) and bools store 0/1.
    // The shared owner is supplied by G4; a raw D3D texture pointer is never truncated into FX2 words.
    bool setTexture(Handle,std::shared_ptr<void>); bool getTexture(Handle,std::shared_ptr<void>&) const;
    bool getTextureRaw(Handle,void*&) const;   // the stored pointer only: no reference-count change, no copy of the owner (the effect holds the reference)
    // skip (optional): one byte per pass state; a non-zero byte means the caller already applied that state (M10 flat pass block).
    bool applyPass(uint32_t technique,uint32_t pass,Callbacks&,const std::vector<uint8_t>* skip=nullptr) const;
    Value evaluate(const Value&) const;
    std::vector<float> evaluate(const Program&,std::vector<float> output={}) const;
    // The newest write (a counter) to any parameter the constants of `shader` are built from: equal stamps = equal constants.
    uint64_t constantsStamp(const Shader&) const;
    Registers mapConstants(const Shader&) const;
    void mapConstantsInto(const Shader&,Registers&) const; // reuses the vectors of `regs` (the draw path keeps one scratch per thread)
    // Packs MojoShader's dense MSL buffer(0) float4/int4/bool arrays, in reflection order.
    Bytes packConstants(const Shader&,const Registers&) const;
    // [CHOSEN, not recovered] M13 pass plan support (Platform/Gfx/Metal/EffectPlan.inc): read-only views for a plan the facade makes once per pass. No behaviour
    // of the runtime changes.
    struct CopyRun { uint32_t parameter, source, target, count, set, type; };   // set: 0 bool, 1 int, 2 float registers; type: parameter word type
    struct CopyPlan {
        bool valid = false;
        std::vector<float> image;
        std::vector<uint8_t> known;
        std::vector<int32_t> imageI;
        std::vector<uint8_t> knownI;
        std::vector<uint8_t> imageB;   // bool registers (Registers::b)
        std::vector<uint8_t> knownB;
        std::vector<CopyRun> runs;
        std::vector<std::pair<uint32_t, float>> statics;   // applied after the runs, as in the generic order
        std::vector<std::pair<uint32_t, int32_t>> staticsI;
        std::vector<std::pair<uint32_t, uint8_t>> staticsB;
    };
    const CopyPlan& planCopy(const Shader& shader) const { return copyPlanOf(shader); }
    const std::vector<Handle>& planHandles(const Shader& shader) const { return handlesOf(shader); }
    const Value* planValue(Handle h) const { return value(h); }
    // The device shader record of a shader object; `dynamic` is set when the answer depends on parameter values (a selector) or the object is unknown.
    const Shader* planShader(uint32_t object,bool& dynamic) const;
    uint64_t parameterVersion(uint32_t parameter) const { return versions_[parameter]; }
    // [CHOSEN, not recovered] BF2_DX_CHANGELOG: the last kLogSize writes by clock value. A reader that remembers the clock of its last check asks
    // whether any write since then touched one of its parameters (bit set indexed by parameter) in O(writes since) instead of O(its parameters).
    // Too old a check (more writes than the log holds, or before a twin copy) answers "changed": the caller then takes the full stamp walk.
    uint64_t writeClock() const { return clock_; }
    bool changedSince(uint64_t since, const std::vector<uint64_t>& bits) const {
        if (since < logFloor_ || clock_ - since >= kLogSize) return true;
        for (uint64_t c = since + 1; c <= clock_; ++c) {
            const uint32_t p = log_[c & (kLogSize - 1)];
            if ((p >> 6) < bits.size() && ((bits[p >> 6] >> (p & 63)) & 1)) return true;
        }
        return false;
    }
    const uint32_t* parameterWords(uint32_t parameter) const { return values_[parameter].data(); }
    size_t parameterWordCount(uint32_t parameter) const { return values_[parameter].size(); }
    bool setterIndices(uint32_t parameter,bool rows,std::vector<uint16_t>& out) const;
private:
    // [CHOSEN, not recovered] Resolved parameter names (a lookup scanned every parameter and built strings; the
    // draw path asks for each shader binding on every apply). The description never changes after construction.
    mutable std::recursive_mutex cacheMutex_;   // guards the five lazy caches below (filled on first use by any thread)
    mutable std::unordered_map<std::string, Handle> nameCache_;
    // The parameter handle of every binding of a shader, resolved once (applyPass/mapConstants ran a string hash per binding per draw).
    mutable std::unordered_map<const Shader*, std::vector<Handle>> bindingHandles_;
    const std::vector<Handle>& handlesOf(const Shader&) const;
    // [CHOSEN, not recovered] A shader whose constants are float parameters copied as they are (no preshader, no int/bool/struct binding) gets a
    // plan made once: the register image with its known flags, the static constants, and the runs of words to copy from the parameters.
    // mapConstantsInto then does plain copies. Anything else keeps the generic conversion. BF2_DX_NOCOPYPLAN=1 turns the plans off.
    mutable std::unordered_map<const Shader*, CopyPlan> copyPlans_;
    const CopyPlan& copyPlanOf(const Shader&) const;
    static bool planStruct(const Binding& binding,const Value& value,uint32_t parameter,size_t wordCount,CopyPlan& plan);   // BF2_DX_STRUCTPLAN
    bool planProven(const Shader& shader,const CopyPlan& plan) const;
    mutable std::unordered_map<const Program*, std::vector<Handle>> programHandles_; // preshader inputs, resolved once
    mutable std::unordered_map<uint32_t, size_t> shaderIndex_; // FX2 object -> index in data_.shaders (resolveShader scanned them all per draw)
    Handle resolveParameterName(const std::string& name) const;
    bool valid_ = true;
    std::shared_ptr<Description> dataOwner_;   // shared with the twins
    Description& data_;
    std::vector<Words> values_;
    std::vector<uint64_t> versions_;   // per parameter: the value of clock_ at its last write
    uint64_t clock_ = 1;
    static constexpr uint64_t kLogSize = 256;   // power of two
    uint32_t log_[kLogSize] = {};               // log_[c % kLogSize] = the parameter written at clock value c
    uint64_t logFloor_ = 1;                     // writes at or before this clock value are not in the log
    void noteWrite(uint32_t parameter) { versions_[parameter] = ++clock_; log_[clock_ & (kLogSize - 1)] = parameter; }
    std::vector<std::vector<std::shared_ptr<void>>> textures_;
    bool borrow_ = false;                       // see the twin constructor
    std::vector<uint64_t> textureVersions_;   // per parameter: the value of textureClock_ at its last setTexture (kept apart from versions_: constants do not depend on textures)
    uint64_t textureClock_ = 1, textureStart_ = 1;   // textureStart_: the clock of the base when this twin copied it
    const Value* value(Handle) const;
    struct Component { size_t word; uint32_t type; };
    std::vector<Component>& components(Handle) const;
    bool setStruct(Handle,const void* data,size_t bytes);
    void listComponents(Handle,std::vector<Component>&) const;
    Type viewType(Handle) const;
    // The numeric shape of viewType(h) without copying the name and the member list (setters call it for every parameter write).
    struct Shape { uint32_t type=0,cls=0,rows=0,columns=0,elements=0; };
    Shape viewShape(Handle) const;
    bool setNumeric(Handle,uint32_t,const void*,size_t);
    bool getNumeric(Handle,uint32_t,void*,size_t) const;
    const Shader* resolveShader(uint32_t object,uint32_t depth=0) const;
    void applySampler(const Value&,uint32_t stage,uint32_t slot,Callbacks&) const;
};
[[noreturn]] void refuse(const std::string& method,const std::string& detail);
} // namespace bf2fx
