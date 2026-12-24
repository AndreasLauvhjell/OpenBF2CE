// [CHOSEN, not recovered] See RaDirect.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/ThunkAbi.h"
#include "RaDirect.h"
#include "RaShader.h"

#include "../../../RendDX9Abi/HfeAbi.h"
#include "../../../RendDX9Abi/PluginAbi.h"
#include "../../../RendDX9Abi/PluginEntry.h"
#include "../../../RendDX9Abi/Frontier.h"

#include "../../Core/PerfCache.h"
#include "../../Platform/Gfx11/FastParams.h"

#include <map>
#include <string.h>
#if defined(_M_IX86) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_stateManager;
void* stateManagerCurrent();                  // StateManager.cpp: the context manager of this thread, else g_stateManager
void stateManagerConstantMirror(bool pixel, Ra::ConstantMirror& out);     // StateManager.cpp
void* stateManagerCurrent();                                                       // StateManager.cpp: the manager of this thread (a drawing context has its own)
void stateManagerPush();                                                            // StateManager.cpp
void stateManagerPop();                                                             // StateManager.cpp

namespace Ra {

namespace {

const unsigned short kNoSource = 0xFFFF;
const unsigned int   kMaxFloats = 4096;
const unsigned int   kSharedParameter = 1;          // D3DX_PARAMETER_SHARED, missing from D3dx9Fallback.h

thread_local bool s_passActive = false;   // Q2: per thread, a context thread draws with its own effect pass
thread_local bool s_commitNeeded = true;

ID3DXEffectStateManager* stateManager() { return static_cast<ID3DXEffectStateManager*>(stateManagerCurrent()); }

// Writes down what D3DX wants to set. Nothing reaches the device or the engine's state manager.
class ProbeStateManager : public ID3DXEffectStateManager
{
public:
    struct Constant { bool pixel; unsigned int reg; float value[4]; };
    std::vector<Constant>     constants;
    std::vector<unsigned int> stages;
    IDirect3DBaseTexture9*    expected;
    IDirect3DPixelShader9*    pixelShader;        // the last one that was set; the effect owns it
    bool                      other;

    ProbeStateManager() : expected(0), pixelShader(0), other(false) {}
    void clear() { constants.clear(); stages.clear(); other = false; }

    STDMETHOD(QueryInterface)(REFIID, void** out) { *out = this; return S_OK; }     // lives on the stack of its user
    STDMETHOD_(ULONG, AddRef)()                   { return 2; }
    STDMETHOD_(ULONG, Release)()                  { return 1; }
    STDMETHOD(SetTransform)(D3DTRANSFORMSTATETYPE, CONST D3DMATRIX*) { return note(); }
    STDMETHOD(SetMaterial)(CONST D3DMATERIAL9*)   { return note(); }
    STDMETHOD(SetLight)(DWORD, CONST D3DLIGHT9*)  { return note(); }
    STDMETHOD(LightEnable)(DWORD, BOOL)           { return note(); }
    STDMETHOD(SetRenderState)(D3DRENDERSTATETYPE, DWORD) { return note(); }
    STDMETHOD(SetTexture)(DWORD stage, LPDIRECT3DBASETEXTURE9 texture)
    {
        if (!expected || texture != expected)
            return note();
        stages.push_back(stage);
        return S_OK;
    }
    STDMETHOD(SetTextureStageState)(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) { return note(); }
    STDMETHOD(SetSamplerState)(DWORD, D3DSAMPLERSTATETYPE, DWORD) { return note(); }
    STDMETHOD(SetNPatchMode)(FLOAT)               { return note(); }
    STDMETHOD(SetFVF)(DWORD)                      { return note(); }
    STDMETHOD(SetVertexShader)(LPDIRECT3DVERTEXSHADER9) { return note(); }
    STDMETHOD(SetVertexShaderConstantF)(UINT reg, CONST FLOAT* data, UINT count) { return take(false, reg, data, count); }
    STDMETHOD(SetVertexShaderConstantI)(UINT, CONST INT*, UINT)  { return note(); }
    STDMETHOD(SetVertexShaderConstantB)(UINT, CONST BOOL*, UINT) { return note(); }
    STDMETHOD(SetPixelShader)(LPDIRECT3DPIXELSHADER9 shader) { pixelShader = shader; return note(); }
    STDMETHOD(SetPixelShaderConstantF)(UINT reg, CONST FLOAT* data, UINT count) { return take(true, reg, data, count); }
    STDMETHOD(SetPixelShaderConstantI)(UINT, CONST INT*, UINT)   { return note(); }
    STDMETHOD(SetPixelShaderConstantB)(UINT, CONST BOOL*, UINT)  { return note(); }

private:
    HRESULT note() { other = true; return S_OK; }
    HRESULT take(bool pixel, unsigned int reg, const float* data, unsigned int count)
    {
        for (unsigned int i = 0; i < count; ++i)
        {
            Constant c;
            c.pixel = pixel;
            c.reg = reg + i;
            ::memcpy(c.value, data + 4 * i, sizeof(c.value));
            constants.push_back(c);
        }
        return S_OK;
    }
};

float probeValue(unsigned int index) { return 100.5f + static_cast<float>(index); }

// From the packed layout of SetValue to the layout of the typed setter (16 floats per matrix, 4 per vector of an array).
unsigned int setterIndex(const D3DXPARAMETER_DESC& desc, unsigned int packed)
{
    const unsigned int perElement = desc.Rows * desc.Columns;
    if (desc.Class == D3DXPC_MATRIX_ROWS || desc.Class == D3DXPC_MATRIX_COLUMNS)
    {
        const unsigned int in = packed % perElement;
        return packed / perElement * 16u + in / desc.Columns * 4u + in % desc.Columns;
    }
    if (desc.Class == D3DXPC_VECTOR && desc.Elements)
        return packed / perElement * 4u + packed % perElement;
    return packed;
}

bool makeRuns(RaDirectBinding& b, const ProbeStateManager& probe, unsigned int floats)
{
    typedef std::map<std::pair<bool, unsigned int>, std::vector<unsigned short> > Registers;
    Registers registers;
    for (size_t i = 0; i < probe.constants.size(); ++i)
    {
        const ProbeStateManager::Constant& c = probe.constants[i];
        std::vector<unsigned short> sources(4, kNoSource);
        bool any = false;
        for (unsigned int k = 0; k < 4; ++k)
        {
            const float index = c.value[k] - probeValue(0);
            if (index >= 0.0f && index < static_cast<float>(floats) && probeValue(static_cast<unsigned int>(index)) == c.value[k])
            {
                const unsigned int source = setterIndex(b.desc, static_cast<unsigned int>(index));
                sources[k] = static_cast<unsigned short>(source);
                if (source + 1u > b.floatsNeeded)
                    b.floatsNeeded = source + 1u;
                any = true;
            }
            else if (c.value[k] != 0.0f)
                return false;       // computed from the parameter, or another parameter in the same range
        }
        if (!any)
            return false;
        registers[std::make_pair(c.pixel, c.reg)] = sources;
    }
    for (Registers::const_iterator it = registers.begin(); it != registers.end(); ++it)
    {
        if (b.runs.empty() || b.runs.back().pixel != it->first.first || b.runs.back().first + b.runs.back().count != it->first.second)
        {
            RaRegisterRun run;
            run.pixel = it->first.first;
            run.straight = true;
            run.first = it->first.second;
            run.count = 0;
            b.runs.push_back(run);
        }
        RaRegisterRun& run = b.runs.back();
        run.source.insert(run.source.end(), it->second.begin(), it->second.end());
        ++run.count;
    }
    for (size_t r = 0; r < b.runs.size(); ++r)
        for (size_t k = 0; k < b.runs[r].source.size(); ++k)
            if (b.runs[r].source[k] == kNoSource || b.runs[r].source[k] != b.runs[r].source[0] + k)
                b.runs[r].straight = false;
    return true;
}

// Inside a pass of the effect with the probe installed. Leaves the effect's values as they were.
void bindOne(RaDirectBinding& b, ProbeStateManager& probe, IDirect3DBaseTexture9* texture, D3DXHANDLE technique)
{
    ID3DXEffect* const effect = b.effect;
    if (FAILED(effect->GetParameterDesc(b.handle, &b.desc)) || (b.desc.Flags & kSharedParameter))
        return;                     // a shared parameter is read by other effects too
    if (!effect->IsParameterUsed(b.handle, technique))
    {
        b.kind = RaDirectBinding::Unused;
        return;
    }

    probe.clear();
    if (b.desc.Type == D3DXPT_TEXTURE || b.desc.Type == D3DXPT_TEXTURE2D)
    {
        IDirect3DBaseTexture9* old = 0;
        if (!texture || b.desc.Elements || FAILED(effect->GetTexture(b.handle, &old)))
            return;
        probe.expected = texture;
        if (SUCCEEDED(effect->SetTexture(b.handle, texture)) && SUCCEEDED(effect->CommitChanges()) && !probe.other
            && probe.constants.empty() && !probe.stages.empty())
        {
            b.stages = probe.stages;
            b.kind = RaDirectBinding::Stages;
        }
        probe.expected = 0;
        effect->SetTexture(b.handle, old);
        effect->CommitChanges();
        if (old)
            old->Release();
        return;
    }

    const unsigned int floats = b.desc.Bytes / sizeof(float);
    if ((b.desc.Type != D3DXPT_FLOAT && b.desc.Class != D3DXPC_STRUCT) || !floats || floats > kMaxFloats)
        return;
    std::vector<float> old(floats), pattern(floats);
    if (FAILED(effect->GetValue(b.handle, &old[0], b.desc.Bytes)))
        return;
    for (unsigned int i = 0; i < floats; ++i)
        pattern[i] = probeValue(i);
    if (SUCCEEDED(effect->SetValue(b.handle, &pattern[0], b.desc.Bytes)) && SUCCEEDED(effect->CommitChanges()) && !probe.other
        && probe.stages.empty() && !probe.constants.empty())
    {
        if (makeRuns(b, probe, floats))
            b.kind = RaDirectBinding::Registers;
        else
        {
            b.runs.clear();
            b.floatsNeeded = 0;
        }
    }
    effect->SetValue(b.handle, &old[0], b.desc.Bytes);
    effect->CommitChanges();
}

void bindSet(RaDirectSet* out, const std::vector<RaBoundParameter>* set, ID3DXEffect* effect, ProbeStateManager& probe,
             IDirect3DBaseTexture9* texture, D3DXHANDLE technique, unsigned int* kinds, std::string& slow)
{
    for (int part = 0; part < 5; ++part)
        for (size_t i = 0; i < set[part].size(); ++i)
        {
            RaDirectBinding b;
            b.kind = RaDirectBinding::Effect;
            b.effect = effect;
            b.handle = ::renddx9abi::d3dxHandle(set[part][i].handle);
            ::memset(&b.desc, 0, sizeof(b.desc));
            b.floatsNeeded = 0;
            b.lastValid = false;
            b.fast = 0;
            b.fastToken = 0;
            bindOne(b, probe, texture, technique);
            if (b.kind == RaDirectBinding::Stages)
            {
                // The DX11/DX12 facade sends every texture its effect holds again at each commit, so a texture that went to the stage behind its back would be replaced by an older one.
                // It stays with the effect there; a draw run asks the effect for the stages.
                void* api = 0;
                if (SUCCEEDED(effect->QueryInterface(*reinterpret_cast<const IID*>(bf2fastparams::kIid), &api)) && api)
                {
                    effect->Release();
                    b.kind = RaDirectBinding::Effect;
                    b.stages.clear();
                }
            }
            if (b.kind == RaDirectBinding::Effect)   // BF2_DX_RADIRECT: only the DX11/DX12 facade answers this interface; D3DX gives E_NOINTERFACE and nothing changes
            {
                void* api = 0;
                if (SUCCEEDED(effect->QueryInterface(*reinterpret_cast<const IID*>(bf2fastparams::kIid), &api)) && api)
                {
                    effect->Release();      // the binding keeps the raw effect pointer, as it does for b.effect
                    b.fast = static_cast<bf2fastparams::Api*>(api);
                    b.fastToken = b.fast->bind(b.handle);
                    if (!b.fastToken)
                        b.fast = 0;
                }
            }
            ++kinds[b.kind];
            if (b.kind == RaDirectBinding::Effect)
                slow += " " + set[part][i].name;
            out[part].bindings.push_back(b);
        }
}

struct CachedBindings
{
    int                  serial;        // RaShader::m_buildSerial
    RaTechniqueBindings* bindings;
    CachedBindings() : serial(-1), bindings(0) {}
};

void forget(RaDirectSet* set)
{
    for (int part = 0; part < 5; ++part)
        for (size_t i = 0; i < set[part].bindings.size(); ++i)
            set[part].bindings[i].lastValid = false;
}

RaDirectBinding* binding(void* handle) { return static_cast<RaDirectBinding*>(handle); }

// Whether the effect already holds these bytes. Otherwise remembers them: the caller sets them now.
bool effectHolds(RaDirectBinding* b, const void* data, unsigned int bytes)
{
    if (b->lastValid && b->last.size() == bytes && (!bytes || ::memcmp(&b->last[0], data, bytes) == 0))
        return true;
    b->last.assign(static_cast<const unsigned char*>(data), static_cast<const unsigned char*>(data) + bytes);
    b->lastValid = true;
    s_commitNeeded = true;
    return false;
}

void writeRegisters(bool pixel, unsigned int first, const float* data, unsigned int count)
{
    if (pixel)
        stateManager()->SetPixelShaderConstantF(first, data, count);
    else
        stateManager()->SetVertexShaderConstantF(first, data, count);
}

// `values` in the layout of the typed setter. Registers the caller does not fill completely keep what they hold, as the
// tail of a partly set array does in the effect.
void writeRuns(const RaDirectBinding* b, const float* values, unsigned int count)
{
    const size_t runs = b->runs.size();
    const RaRegisterRun* run = runs ? &b->runs[0] : 0;
    for (size_t r = 0; r < runs; ++r, ++run)
    {
        const unsigned short* const source = &run->source[0];
        if (run->straight && source[0] + 4u * run->count <= count)
        {
            writeRegisters(run->pixel, run->first, values + source[0], run->count);
            continue;
        }
        float gathered[4 * 256];
        unsigned int filled = 0;
        for (; filled < run->count && filled < 256u; ++filled)
        {
            const unsigned short* const s = source + 4 * filled;
            if ((s[0] != kNoSource && s[0] >= count) || (s[1] != kNoSource && s[1] >= count)
                || (s[2] != kNoSource && s[2] >= count) || (s[3] != kNoSource && s[3] >= count))
                break;
            float* const out = gathered + 4 * filled;
            out[0] = s[0] == kNoSource ? 0.0f : values[s[0]];
            out[1] = s[1] == kNoSource ? 0.0f : values[s[1]];
            out[2] = s[2] == kNoSource ? 0.0f : values[s[2]];
            out[3] = s[3] == kNoSource ? 0.0f : values[s[3]];
        }
        if (filled)
            writeRegisters(run->pixel, run->first, gathered, filled);
    }
}

bool isMatrix(const RaDirectBinding* b) { return b->desc.Class == D3DXPC_MATRIX_ROWS || b->desc.Class == D3DXPC_MATRIX_COLUMNS; }

// BF2_DX_RADIRECT: the facade writes the floats of a bound parameter straight into its value store. False: use the normal setter.
bool fastWrite(RaDirectBinding* b, const float* values, unsigned int count)
{
    return b && b->fast && b->fastToken && values && count && b->fast->setFloats(b->fastToken, values, count);
}

// A setter that does not fit the parameter's shape: the binding goes back to the effect for good.
void useEffect(RaDirectBinding* b)
{
    if (b->kind == RaDirectBinding::Effect)
        return;
    ::renddx9abi::logf("[raDirect] %s: a setter that does not fit, left to the effect", b->desc.Name ? b->desc.Name : "?");
    b->kind = RaDirectBinding::Effect;
    b->lastValid = false;
}

// True when the values have been dealt with.
bool writeValues(RaDirectBinding* b, bool fits, const float* values, unsigned int count)
{
    if (b->kind == RaDirectBinding::Registers)
    {
        if (fits)
        {
            writeRuns(b, values, count);
            return true;
        }
        useEffect(b);
    }
    return effectHolds(b, values, count * static_cast<unsigned int>(sizeof(float)));
}

// The effect and handle a setter falls back to.
ID3DXEffect* target(void* effect, const RaDirectBinding* b) { return b ? b->effect : static_cast<ID3DXEffect*>(effect); }
D3DXHANDLE targetHandle(void* handle, const RaDirectBinding* b) { return b ? b->handle : ::renddx9abi::d3dxHandle(handle); }

// What every holder's binder table starts with (RaShader.cpp's tables; applyParameterVector calls the same entry). Never created.
struct RaParamBinder
{
    virtual int apply(void* effect, void* handle) = 0;
protected:
    ~RaParamBinder() {}
};

// Adds the steps for one parameter whose holder is `holder`.
void addSteps(std::vector<RaFastStep>& steps, RaDirectBinding* b, unsigned char* holder, unsigned int offset)
{
    if (b->kind == RaDirectBinding::Unused)
        return;
    void* const table = *reinterpret_cast<void**>(holder);
    RaFastStep step;
    ::memset(&step, 0, sizeof(step));
    step.table = table;
    step.holder = offset;
    step.from = RaFastStep::Holder;
    step.binding = b;

    const bool single = !b->desc.Elements;
    const bool vector = single && b->desc.Class == D3DXPC_VECTOR;
    unsigned int floats = 0;
    if (b->kind == RaDirectBinding::Registers)
    {
        if (table == raHolderVec4() && vector)                                       { step.from = RaFastStep::Payload; floats = 4; }
        else if (table == raHolderFloatSplat() && vector)                            { step.from = RaFastStep::Splat;   floats = 4; }
        else if (table == raHolderFloat() && single && b->desc.Class == D3DXPC_SCALAR) { step.from = RaFastStep::Payload; floats = 1; }
        else if (table == raHolderVec3() && single && !isMatrix(b))                  { step.from = RaFastStep::Payload; floats = 3; }
        else if (table == raHolderVec2() && single && !isMatrix(b))                  { step.from = RaFastStep::Payload; floats = 2; }
        else if (table == raHolderMat4() && single && isMatrix(b))                   { step.from = RaFastStep::Payload; floats = 16; }
        else if (table == raHolderLightRecordPointer() && b->desc.Class == D3DXPC_STRUCT) { step.from = RaFastStep::Pointer; floats = 17; }
    }
    else if (b->kind == RaDirectBinding::Stages && table == raHolderTexture())
    {
        step.from = RaFastStep::RawTexture;
        for (size_t i = 0; i < b->stages.size(); ++i)
        {
            step.reg = b->stages[i];
            steps.push_back(step);
        }
        return;
    }
    if (step.from == RaFastStep::Holder || b->floatsNeeded > floats)
    {
        step.from = RaFastStep::Holder;
        steps.push_back(step);
        return;
    }
    for (size_t r = 0; r < b->runs.size(); ++r)
    {
        const RaRegisterRun& run = b->runs[r];
        step.pixel = run.pixel;
        step.reg = run.first;
        step.count = run.count;
        step.first = run.source[0];
        step.source = &run.source[0];
        step.shape = run.straight ? RaFastStep::Straight : RaFastStep::Gathered;
#if defined(_M_IX86) || defined(_M_X64)
        if (floats == 16u && run.count <= 4u && run.source[0] == 0)
        {
            bool transposed = true;
            for (unsigned int k = 0; k < 4u * run.count; ++k)
                transposed = transposed && run.source[k] == k / 4u + 4u * (k % 4u);
            if (transposed)
                step.shape = RaFastStep::Transposed;
        }
#endif
        steps.push_back(step);
    }
}

} // anonymous namespace

void raDirectApply(RaDirectSet& set, unsigned char* block, const std::vector<RaBoundParameter>& parameters, const std::vector<int>& offsets)
{
    if (!set.ready)
    {
        set.ready = true;
        set.steps.clear();
        for (size_t i = 0; i < set.bindings.size(); ++i)
        {
            const unsigned int offset = static_cast<unsigned int>(offsets[parameters[i].offset]);
            addSteps(set.steps, &set.bindings[i], block + offset, offset);
        }
    }
    const size_t stepCount = set.steps.size();
    if (!stepCount)
        return;

    static thread_local ConstantMirror s_mirror[2];   // openbf2.mt.drawContexts: per thread, a context thread has its own manager
    static thread_local void* s_owner = 0;
    if (s_owner != stateManagerCurrent())
    {
        s_owner = stateManagerCurrent();
        stateManagerConstantMirror(false, s_mirror[0]);
        stateManagerConstantMirror(true, s_mirror[1]);
    }
    namespace pc = ::dice::hfe::perfcache;
    const bool skipEqual = pc::on(pc::Constants);      // openbf2.perf.cache.constants
    const bool recording = raRunRecording();            // BF2_DX_DRAWRUN: only holders and textures here, a technique with register steps takes no runs

    const RaFastStep* step = &set.steps[0];
    const RaFastStep* const end = step + stepCount;
    for (; step != end; ++step)
    {
        unsigned char* const holder = block + step->holder;
        if (step->table != *reinterpret_cast<void**>(holder))
        {
            set.ready = false;      // another kind of holder at this place: make the list again and apply all of it
            raDirectApply(set, block, parameters, offsets);
            return;
        }
        const float* value;
        float splat[4];
        switch (step->from)
        {
        case RaFastStep::Payload:
            value = reinterpret_cast<const RaParamVec4*>(holder)->value;        // every holder keeps its value behind the binder table (RaParameterBlocks.h)
            break;
        case RaFastStep::Pointer:
            value = static_cast<const float*>(reinterpret_cast<const RaParamRef*>(holder)->value);
            break;
        case RaFastStep::Splat:
            splat[0] = splat[1] = splat[2] = splat[3] = reinterpret_cast<const RaParamFloat*>(holder)->value;
            value = splat;
            break;
        case RaFastStep::RawTexture:
            if (recording)
                raRunTexture(step->reg, static_cast<IDirect3DBaseTexture9*>(reinterpret_cast<const RaParamRef*>(holder)->value));
            else
                stateManager()->SetTexture(step->reg, static_cast<IDirect3DBaseTexture9*>(reinterpret_cast<const RaParamRef*>(holder)->value));
            continue;
        default:
            reinterpret_cast<RaParamBinder*>(holder)->apply(0, step->binding);
            continue;
        }

        const unsigned int count = step->count;
        float made[4 * 17];
        if (step->shape == RaFastStep::Straight)
            value += step->first;
#if defined(_M_IX86) || defined(_M_X64)
        else if (step->shape == RaFastStep::Transposed)
        {
            __m128 row0 = _mm_loadu_ps(value), row1 = _mm_loadu_ps(value + 4), row2 = _mm_loadu_ps(value + 8), row3 = _mm_loadu_ps(value + 12);
            _MM_TRANSPOSE4_PS(row0, row1, row2, row3);
            _mm_storeu_ps(made, row0);
            _mm_storeu_ps(made + 4, row1);
            _mm_storeu_ps(made + 8, row2);
            _mm_storeu_ps(made + 12, row3);
            value = made;
        }
#endif
        else
        {
            const unsigned short* source = step->source;
            for (float* out = made, *const last = made + 4 * count; out != last; ++out, ++source)
                *out = *source == kNoSource ? 0.0f : value[*source];
            value = made;
        }

        // As the state manager's own write (constFileWrite).
        ConstantMirror* const mirror = &s_mirror[step->pixel];
        const unsigned int reg = step->reg;
        float* const kept = mirror->data[reg];
        unsigned char* const dirty = mirror->dirty + reg;
        if (skipEqual && ::memcmp(kept, value, 16u * count) == 0)
        {
            const unsigned char* const sent = mirror->sent + reg;
            unsigned int i = 0;
            while (i < count && (sent[i] | dirty[i]))
                ++i;
            if (i == count)
                continue;
        }
        ::memcpy(kept, value, 16u * count);
        ::memset(dirty, 0xFF, count);
        if (*mirror->minReg > reg)
            *mirror->minReg = reg;
        if (*mirror->maxReg < reg + count)
            *mirror->maxReg = reg + count;
    }
}

RaTechniqueBindings* raDirectBindings(RaShader* shader)
{
    // [CHOSEN, not recovered] openbf2.mt.drawContexts: the cache is per thread (the draw thread and every recording thread build and use their own bindings: steps, ready flags and the last values are written without a lock)
    static thread_local std::map<std::pair<RaShader*, void*>, CachedBindings> s_cache;
    CachedBindings& cached = s_cache[std::make_pair(shader, shader->m_activeTechnique)];
    if (cached.bindings && cached.serial == shader->m_buildSerial)
    {
        forget(cached.bindings->templates);
        forget(cached.bindings->instances);
        return cached.bindings;
    }
    if (!cached.bindings)
        cached.bindings = new RaTechniqueBindings;
    for (int part = 0; part < 5; ++part)
    {
        cached.bindings->templates[part] = RaDirectSet();
        cached.bindings->instances[part] = RaDirectSet();
    }
    cached.serial = shader->m_buildSerial;

    ID3DXEffect* const effect = static_cast<ID3DXEffect*>(shader->m_effect);
    cached.bindings->effect = effect;
    cached.bindings->api = 0;
    void* api = 0;
    if (drawRunMode(DrawRunMeshes) && SUCCEEDED(effect->QueryInterface(*reinterpret_cast<const IID*>(bf2fastparams::kIid), &api)) && api)
    {
        effect->Release();                          // the bindings keep the raw pointer, as every binding does
        cached.bindings->api = static_cast<bf2fastparams::Api*>(api);
    }
    const D3DXHANDLE technique = ::renddx9abi::d3dxHandle(shader->m_activeTechnique);
    ProbeStateManager probe;
    IDirect3DTexture9* texture = 0;
    shader->m_device->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, 0);

    effect->SetStateManager(&probe);
    effect->SetTechnique(technique);
    unsigned int passes = 0, kinds[4] = { 0, 0, 0, 0 };
    std::string slow;
    const bool begun = SUCCEEDED(effect->Begin(&passes, 7u));
    const bool inPass = begun && SUCCEEDED(effect->BeginPass(0));
    // Outside a pass nothing is sent and every used parameter stays with the effect.
    bindSet(cached.bindings->templates, shader->m_templateParameters, effect, probe, texture, technique, kinds, slow);
    bindSet(cached.bindings->instances, shader->m_instanceParameters, effect, probe, texture, technique, kinds, slow);
    if (inPass)
        effect->EndPass();
    if (begun)
        effect->End();
    effect->SetStateManager(stateManager());        // what effectManagerGetEffect gave it
    if (texture)
        texture->Release();
    cached.bindings->registers = kinds[RaDirectBinding::Registers] != 0;

    ::renddx9abi::logf("[raDirect] %s: %u to registers, %u to texture stages, %u unused, %u left to the effect:%s", shader->m_name.c_str(),
                       kinds[RaDirectBinding::Registers], kinds[RaDirectBinding::Stages], kinds[RaDirectBinding::Unused],
                       kinds[RaDirectBinding::Effect], slow.c_str());
    return cached.bindings;
}

// [CHOSEN, not recovered] For RaShader::build, which needs the shader model of an effect. Retail (PE 0x1004B4E0) runs an empty pass on the shared state manager
// and reads the pixel shader back from it. Here build() also runs on a thread that records a draw list, when an object with a new shader comes into view, while
// the draw thread uses that manager. Two writers of its pending list can lose an entry: the state keeps its pending bit, is not in the list, and is never sent
// again (seen: DESTBLEND stayed ZERO, so every blended draw was black where it is transparent). The probe takes the pass instead; the shared manager gets no call.
// A pass that sets no pixel shader gives null; retail then found the shader of an earlier draw.
void* raDirectPixelShader(void* d3dxEffect)
{
    ID3DXEffect* const effect = static_cast<ID3DXEffect*>(d3dxEffect);
    unsigned int passes = 0;
    if (stateManagerCurrent() != g_stateManager)
    {
        // A thread with a drawing context: its effects answer to the manager of the context, whichever is installed, and no other thread uses that one.
        stateManagerPush();
        effect->Begin(&passes, 7u);
        effect->BeginPass(0);
        effect->EndPass();
        effect->End();
        void* const shader = stateManagerCurrentPixelShader();
        stateManagerPop();
        return shader;
    }

    ProbeStateManager probe;
    effect->SetStateManager(&probe);
    if (SUCCEEDED(effect->Begin(&passes, 7u)))
    {
        if (SUCCEEDED(effect->BeginPass(0)))
            effect->EndPass();
        effect->End();
    }
    effect->SetStateManager(stateManager());        // what effectManagerGetEffect gave it
    return probe.pixelShader;
}

void raDirectPassActive(bool active)
{
    s_passActive = active;
    s_commitNeeded = !active;       // BeginPass has just sent every value the effect holds
}

bool raDirectCommitNeeded()
{
    if (!s_passActive)
        return true;
    const bool needed = s_commitNeeded;
    s_commitNeeded = false;
    return needed;
}

int raSetVector(void* effect, void* handle, const float* value)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        raRunFloats(b, !b->desc.Elements && (b->desc.Class == D3DXPC_VECTOR || b->desc.Class == D3DXPC_SCALAR) ? RaRunPacked : RaRunMisfit, value, 4u);
        return 0;
    }
    if (b && writeValues(b, !b->desc.Elements && b->desc.Class == D3DXPC_VECTOR, value, 4u))
        return 0;
    if (b && !b->desc.Elements && b->desc.Class == D3DXPC_VECTOR && fastWrite(b, value, b->desc.Columns))
        return 0;
    return target(effect, b)->SetVector(targetHandle(handle, b), reinterpret_cast<const D3DXVECTOR4*>(value));
}

int raSetFloats(void* effect, void* handle, const float* values, unsigned int count)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        raRunFloats(b, !b->desc.Elements && (b->desc.Class == D3DXPC_VECTOR || b->desc.Class == D3DXPC_SCALAR) && count <= b->desc.Columns ? RaRunPacked : RaRunMisfit, values, count);
        return 0;
    }
    if (b && writeValues(b, !b->desc.Elements && !isMatrix(b) && b->floatsNeeded <= count, values, count))
        return 0;
    if (b && !b->desc.Elements && !isMatrix(b) && fastWrite(b, values, count))
        return 0;
    return target(effect, b)->SetFloatArray(targetHandle(handle, b), values, count);
}

int raSetFloat(void* effect, void* handle, float value)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        raRunFloats(b, b->desc.Class == D3DXPC_SCALAR && !b->desc.Elements ? RaRunPacked : RaRunMisfit, &value, 1u);
        return 0;
    }
    if (b && writeValues(b, b->desc.Class == D3DXPC_SCALAR && !b->desc.Elements, &value, 1u))
        return 0;
    if (b && b->desc.Class == D3DXPC_SCALAR && !b->desc.Elements && fastWrite(b, &value, 1u))
        return 0;
    return target(effect, b)->SetFloat(targetHandle(handle, b), value);
}

int raSetInt(void* effect, void* handle, int value)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        raRunUnchanged(b, &value, sizeof(value));
        return 0;
    }
    if (b)
    {
        useEffect(b);
        if (effectHolds(b, &value, sizeof(value)))
            return 0;
    }
    return target(effect, b)->SetInt(targetHandle(handle, b), value);
}

int raSetBool(void* effect, void* handle, int value)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        raRunUnchanged(b, &value, sizeof(value));
        return 0;
    }
    if (b)
    {
        useEffect(b);
        if (effectHolds(b, &value, sizeof(value)))
            return 0;
    }
    return target(effect, b)->SetBool(targetHandle(handle, b), static_cast<BOOL>(value));
}

int raSetTexture(void* effect, void* handle, IDirect3DBaseTexture9* texture)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        if (b->kind != RaDirectBinding::Stages)
            raRunEffectTexture(b, texture);
        else
            for (size_t i = 0; i < b->stages.size(); ++i)
                raRunTexture(b->stages[i], texture);
        return 0;
    }
    if (b)
    {
        if (b->kind == RaDirectBinding::Stages)
        {
            for (size_t i = 0; i < b->stages.size(); ++i)
                stateManager()->SetTexture(b->stages[i], texture);
            return 0;
        }
        useEffect(b);
        if (effectHolds(b, &texture, sizeof(texture)))      // the effect holds a reference, so the address is not used again
            return 0;
    }
    return target(effect, b)->SetTexture(targetHandle(handle, b), texture);
}

int raSetValue(void* effect, void* handle, const void* data, unsigned int bytes)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && !data)
        return 0;                   // D3DX refuses the empty value
    if (b && raRunRecording())
    {
        raRunFloats(b, (b->desc.Type == D3DXPT_FLOAT || b->desc.Class == D3DXPC_STRUCT) && bytes >= b->desc.Bytes ? RaRunPacked : RaRunMisfit, static_cast<const float*>(data),
                    bytes / static_cast<unsigned int>(sizeof(float)));
        return 0;
    }
    if (b && writeValues(b, !isMatrix(b) && !(b->desc.Class == D3DXPC_VECTOR && b->desc.Elements), static_cast<const float*>(data),
                         bytes / static_cast<unsigned int>(sizeof(float))))
        return 0;
    return target(effect, b)->SetValue(targetHandle(handle, b), data, bytes);
}

int raSetMatrix(void* effect, void* handle, const float* matrix)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && raRunRecording())
    {
        raRunFloats(b, isMatrix(b) && !b->desc.Elements ? RaRunRows : RaRunMisfit, matrix, 16u);
        return 0;
    }
    if (b && writeValues(b, isMatrix(b) && !b->desc.Elements, matrix, 16u))
        return 0;
    return target(effect, b)->SetMatrix(targetHandle(handle, b), reinterpret_cast<const D3DXMATRIX*>(matrix));
}

int raSetMatrixArray(void* effect, void* handle, const float* matrices, unsigned int count)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && count && raRunRecording())
    {
        raRunFloats(b, isMatrix(b) && count <= b->desc.Elements ? RaRunRows : RaRunMisfit, matrices, 16u * count);
        return 0;
    }
    if (b && (!count || writeValues(b, isMatrix(b) && b->desc.Elements != 0, matrices, 16u * count)))
        return 0;
    return target(effect, b)->SetMatrixArray(targetHandle(handle, b), reinterpret_cast<const D3DXMATRIX*>(matrices), count);
}

int raSetMatrixPointers(void* effect, void* handle, const float* const* matrices, unsigned int count)
{
    if (!effect)
    {
        static thread_local std::vector<float> s_flat;   // per thread: drawing contexts draw skinned meshes on several threads at once
        s_flat.resize(16u * count + 1u);
        for (unsigned int i = 0; i < count; ++i)
            ::memcpy(&s_flat[16u * i], matrices[i], 16u * sizeof(float));
        return raSetMatrixArray(0, handle, &s_flat[0], count);
    }
    return static_cast<ID3DXEffect*>(effect)->SetMatrixPointerArray(::renddx9abi::d3dxHandle(handle),
        reinterpret_cast<const D3DXMATRIX**>(const_cast<const float**>(matrices)), count);
}

int raSetVectorArray(void* effect, void* handle, const float* vectors, unsigned int count)
{
    RaDirectBinding* const b = effect ? 0 : binding(handle);
    if (b && count && raRunRecording())
    {
        raRunFloats(b, b->desc.Class == D3DXPC_VECTOR && count <= b->desc.Elements ? RaRunRows : RaRunMisfit, vectors, 4u * count);
        return 0;
    }
    if (b && (!count || writeValues(b, b->desc.Class == D3DXPC_VECTOR && b->desc.Elements != 0, vectors, 4u * count)))
        return 0;
    if (b && count && b->desc.Class == D3DXPC_VECTOR && b->desc.Elements && b->desc.Columns == 4 && fastWrite(b, vectors, 4u * count))
        return 0;
    return target(effect, b)->SetVectorArray(targetHandle(handle, b), reinterpret_cast<const D3DXVECTOR4*>(vectors), count);
}

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
