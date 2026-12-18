// [CHOSEN, not recovered] Source preparation for the terrain-height retail fix.
#ifndef BF2_RENDDX9_SHADERINCLUDEHANDLER_H
#define BF2_RENDDX9_SHADERINCLUDEHANDLER_H
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include <functional>

namespace dice { namespace hfe { namespace dx9rend {

// The engine supplies mounted-file IO and allocation. Device-free compiler checks supply
// filesystem IO; Open, preparation, callback parent forwarding and Close are shared.
class ShaderIncludeHandler final : public ID3DXInclude
{
public:
    using Read = std::function<long(const char*, const void**, unsigned int*)>;
    using Prepare = std::function<void(const char*, unsigned char*, unsigned int&, const void*)>;
    using Release = std::function<void(const void*)>;
    ShaderIncludeHandler(Read read, Prepare prepare, Release release)
        : read(read), prepare(prepare), release(release) {}

    HRESULT STDMETHODCALLTYPE Open(D3DXINCLUDE_TYPE, const char* name, const void* parent,
                                    const void** data, unsigned int* size) override
    {
        if (!name || !data || !size) return static_cast<HRESULT>(-2005529767);
        const long result = read(name, data, size);
        if (result < 0) return static_cast<HRESULT>(result);
        prepare(name, static_cast<unsigned char*>(const_cast<void*>(*data)), *size, parent);
        return 0;
    }
    HRESULT STDMETHODCALLTYPE Close(const void* data) override
    {
        if (!data) return static_cast<HRESULT>(-2005529767);
        release(data);
        return 0;
    }
private:
    Read read;
    Prepare prepare;
    Release release;
};
} } }
#endif
