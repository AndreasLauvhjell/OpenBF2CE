// [CHOSEN, not recovered] OpenBF2 mod: effect compilation on d3dx9_43.dll.
//
// RendDX9.dll binds d3dx9_43.dll (Code/Build/renddx9.cmd, Code/RendDX9Abi/D3dx9_43.def). Its
// D3DXCreateEffectCompiler compiles the whole effect up front through d3dcompiler_43.dll and rejects
// ps_1_x targets, which most retail .fx files contain. With D3DXSHADER_USE_LEGACY_D3DX9_31_DLL
// (0x10000) d3dx9_43.dll forwards D3DXCreateEffectCompiler and D3DXCreateEffect to d3dx9_31.dll,
// whose compiler still accepts ps_1_x (read in d3dx9_43.dll: D3DXCreateEffectCompiler and
// D3DXCreateEffectEx test that flag first).
//
// Policy:
// - createEffectCompiler: the June 2010 compiler first; on failure the same request again with the
//   legacy flag. The compiler object may then come from d3dx9_31.dll; its slot order is the same as
//   d3dx9_25 and d3dx9_43 for every slot D3DX9Subset.h declares [INFERRED: both neighbours were
//   compared in Ghidra, d3dx9_31 itself was not].
// - createLegacyEffectCompiler: always the legacy compiler. For callers that set literals
//   (DiceEffect::applyLiterals): d3dx9_43 compiles before SetLiteral, so literals no longer fold.
// - createEffectFromSource: D3DXCreateEffect first; on failure the legacy compiler produces the
//   effect binary and d3dx9_43.dll creates the effect from it, so every live ID3DXEffect comes from
//   d3dx9_43.dll.
//
// Every fallback is logged, rate-limited, with the caller's label and the first error line of the
// rejected attempt. The macOS build has no legacy DLL and calls straight through.

#ifndef BF2_RENDDX9_D3DXCOMPILE_H
#define BF2_RENDDX9_D3DXCOMPILE_H

#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <string.h>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace d3dxcompile {

// D3DXSHADER_USE_LEGACY_D3DX9_31_DLL of the June 2010 SDK; not in the April 2005 subset headers.
const DWORD kUseLegacyD3dx9_31 = 0x10000;

// Logs one fallback. The first 25 are logged in full, then every 100th as a count.
inline void logLegacyFallback(const char* label, ID3DXBuffer* firstErrors)
{
    static unsigned int s_fallbacks = 0;
    ++s_fallbacks;
    if (s_fallbacks > 25 && (s_fallbacks % 100) != 0)
        return;

    char firstLine[160] = "(no error text)";
    if (firstErrors && firstErrors->GetBufferPointer())
    {
        const char* text = static_cast<const char*>(firstErrors->GetBufferPointer());
        // Prefer the first error line; the buffer often starts with warnings.
        const char* error = strstr(text, "error");
        if (error)
        {
            while (error > text && error[-1] != '\n')
                --error;
            text = error;
        }
        size_t length = 0;
        while (length + 1 < sizeof(firstLine) && text[length] && text[length] != '\r'
               && text[length] != '\n')
        {
            ++length;
        }
        memcpy(firstLine, text, length);
        firstLine[length] = 0;
    }
    ::renddx9abi::logf("[OpenBF2 d3dx9_43] %s: June 2010 compiler refused, compiled with d3dx9_31 "
                       "(fallback %u): %s", label ? label : "(effect)", s_fallbacks, firstLine);
}

inline void releaseAndClear(ID3DXBuffer** buffer)
{
    if (buffer && *buffer)
    {
        (*buffer)->Release();
        *buffer = 0;
    }
}

// Creates an effect compiler, retrying with the legacy d3dx9_31 compiler when d3dx9_43 refuses.
// Arguments and result as D3DXCreateEffectCompiler; errorsOut receives the errors of the attempt
// that is returned.
inline HRESULT createEffectCompiler(LPCSTR source, UINT sourceLength, const D3DXMACRO* defines,
                                    LPD3DXINCLUDE include, DWORD flags,
                                    LPD3DXEFFECTCOMPILER* compilerOut, LPD3DXBUFFER* errorsOut,
                                    const char* label)
{
#if defined(_WIN32)
    ID3DXBuffer* firstErrors = 0;
    HRESULT hr = D3DXCreateEffectCompiler(source, sourceLength, defines, include, flags,
                                          compilerOut, &firstErrors);
    if (SUCCEEDED(hr))
    {
        if (errorsOut)
            *errorsOut = firstErrors;
        else
            releaseAndClear(&firstErrors);
        return hr;
    }
    if (compilerOut && *compilerOut)
    {
        (*compilerOut)->Release();
        *compilerOut = 0;
    }
    logLegacyFallback(label, firstErrors);
    releaseAndClear(&firstErrors);
    return D3DXCreateEffectCompiler(source, sourceLength, defines, include,
                                    flags | kUseLegacyD3dx9_31, compilerOut, errorsOut);
#else
    (void)label;
    return D3DXCreateEffectCompiler(source, sourceLength, defines, include, flags, compilerOut,
                                    errorsOut);
#endif
}

// Creates an effect compiler on the legacy d3dx9_31 compiler only (literal-dependent effects).
inline HRESULT createLegacyEffectCompiler(LPCSTR source, UINT sourceLength,
                                          const D3DXMACRO* defines, LPD3DXINCLUDE include,
                                          DWORD flags, LPD3DXEFFECTCOMPILER* compilerOut,
                                          LPD3DXBUFFER* errorsOut)
{
#if defined(_WIN32)
    return D3DXCreateEffectCompiler(source, sourceLength, defines, include,
                                    flags | kUseLegacyD3dx9_31, compilerOut, errorsOut);
#else
    return D3DXCreateEffectCompiler(source, sourceLength, defines, include, flags, compilerOut,
                                    errorsOut);
#endif
}

// Creates an effect from .fx source. Arguments and result as D3DXCreateEffect; when d3dx9_43
// refuses the source, the legacy compiler builds the effect binary and d3dx9_43 creates the
// effect from it. errorsOut receives the errors of the attempt that is returned.
inline HRESULT createEffectFromSource(IDirect3DDevice9* device, LPCVOID source, UINT sourceLength,
                                      const D3DXMACRO* defines, LPD3DXINCLUDE include, DWORD flags,
                                      LPD3DXEFFECTPOOL pool, LPD3DXEFFECT* effectOut,
                                      LPD3DXBUFFER* errorsOut, const char* label)
{
#if defined(_WIN32)
    ID3DXBuffer* firstErrors = 0;
    HRESULT hr = D3DXCreateEffect(device, source, sourceLength, defines, include, flags, pool,
                                  effectOut, &firstErrors);
    if (SUCCEEDED(hr))
    {
        if (errorsOut)
            *errorsOut = firstErrors;
        else
            releaseAndClear(&firstErrors);
        return hr;
    }
    if (effectOut && *effectOut)
    {
        (*effectOut)->Release();
        *effectOut = 0;
    }
    logLegacyFallback(label, firstErrors);
    releaseAndClear(&firstErrors);

    ID3DXEffectCompiler* compiler = 0;
    hr = D3DXCreateEffectCompiler(static_cast<LPCSTR>(source), sourceLength, defines, include,
                                  flags | kUseLegacyD3dx9_31, &compiler, errorsOut);
    if (FAILED(hr))
    {
        if (compiler)
            compiler->Release();
        return hr;
    }
    if (errorsOut)
        releaseAndClear(errorsOut);

    ID3DXBuffer* binary = 0;
    hr = compiler->CompileEffect(flags, &binary, errorsOut);
    compiler->Release();
    if (FAILED(hr))
    {
        releaseAndClear(&binary);
        return hr;
    }
    if (errorsOut)
        releaseAndClear(errorsOut);

    hr = D3DXCreateEffect(device, binary->GetBufferPointer(), binary->GetBufferSize(), defines,
                          include, flags, pool, effectOut, errorsOut);
    binary->Release();
    return hr;
#else
    (void)label;
    return D3DXCreateEffect(device, source, sourceLength, defines, include, flags, pool, effectOut,
                            errorsOut);
#endif
}

} // namespace d3dxcompile
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_D3DXCOMPILE_H
