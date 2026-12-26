#ifndef BF2_GEOM_LAYERPARAMETER_H
#define BF2_GEOM_LAYERPARAMETER_H

// [CHOSEN, not recovered] Stands in front of a texture parameter of an effect. When the engine sets the texture of the next layer, more values that
// belong to this texture go to the effect with it, so the code that draws needs no change. Everything goes on to the engine's own parameter, which
// stays the one that a new or reset effect fills again; draws are recorded and replayed as before.

#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/ShaderParameter.h"
#include "../../RendDX9Abi/BfMemory.h"

#include <atomic>
#include <new>
#include <string>

namespace dice { namespace hfe {

namespace dx9rend
{
    class Effect;
    void* effectGetShaderParameter(Effect* effect, const std::string& name);    // Effect.cpp
}

namespace geom {

class LayerParameter : public dx9rend::ParameterOwner
{
public:
    /// Takes over the reference of the caller to `layer`.
    explicit LayerParameter(dx9rend::ShaderParameter* layer) : m_layer(layer) {}
    virtual ~LayerParameter() { m_layer->release(); }

    int          getRef() const { return m_refCount.load(); }
    int          addRef() { return ++m_refCount; }
    int          release() { const int left = --m_refCount; if (left == 0) delete this; return left; }
    void*        getD3DXParam() const { return m_layer->getD3DXParam(); }
    void         setD3DXParam(void* handle) { m_layer->setD3DXParam(handle); }
    bool         isParameterUsed() const { return m_layer->isParameterUsed(); }
    void         setValue(const void* data, unsigned int count) { m_layer->setValue(data, count); textureSet(data); }
    void         setBool(unsigned char value) { m_layer->setBool(value); }
    void         setInt(int value) { m_layer->setInt(value); }
    void         setFloat(float value) { m_layer->setFloat(value); }
    void         setMatrixPointerArray(const void* const* matrices, unsigned int count) { m_layer->setMatrixPointerArray(matrices, count); }
    unsigned int getTypeCode() const { return m_layer->getTypeCode(); }

protected:
    /// The engine has set `texture` (an EngineTexture, or null): set what belongs to it.
    virtual void textureSet(const void* texture) = 0;
    /// A parameter of the effect with one reference. A shader without the name gives one that does nothing.
    static dx9rend::ShaderParameter* parameterOf(dx9rend::Effect* effect, const char* semantic)
    {
        return static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string(semantic)));
    }

private:
    std::atomic<int>          m_refCount{1};
    dx9rend::ShaderParameter* m_layer;
};

/// The counted handle `handle` of the engine behind a Front (a LayerParameter with the constructor (layer, effect, names...)). With Direct3D 9, or
/// without memory, it gives `handle` back.
template<class Front, class... Names>
void* wrapLayer(void* handle, void* effect, Names... names)
{
    if (!handle || !effect || !::bf2gfx11::active()) return handle;
    void* const storage = ::renddx9abi::engineAlloc(sizeof(dx9rend::ShaderParameter));        // its release() gives the memory back with engineFree
    if (!storage) return handle;
    Front* const front = new Front(static_cast<dx9rend::ShaderParameter*>(handle), static_cast<dx9rend::Effect*>(effect), names...);
    dx9rend::ShaderParameter* const wrapped = new (storage) dx9rend::ShaderParameter(front);  // counts its own reference
    front->release();
    return wrapped;
}

} } }

#endif
