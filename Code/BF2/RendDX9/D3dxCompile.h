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
//   legacy flag, unless the failure is the shader's own deliberate FOOBAR (see below) or the legacy
//   compiler was already tried first. The compiler object may then come from d3dx9_31.dll; its slot
//   order is the same as d3dx9_25 and d3dx9_43 for every slot D3DX9Subset.h declares [INFERRED: both
//   neighbours were compared in Ghidra, d3dx9_31 itself was not].
// - createLegacyEffectCompiler: always the legacy compiler. For callers that set literals
//   (DiceEffect::applyLiterals): d3dx9_43 compiles before SetLiteral, so literals no longer fold.
// - createEffectFromSource: D3DXCreateEffect first; on failure the legacy compiler produces the
//   effect binary and d3dx9_43.dll creates the effect from it, so every live ID3DXEffect comes from
//   d3dx9_43.dll.
//
// Failure diagnostics and memory (BF2_SHADER_FAILCACHE=0 turns the memory off, not the log):
// - Every failed attempt, on either compiler, is logged as "[SHADERFAIL] <effect> [<vs>/<ps>] <stage>
//   on <compiler> hr=0x........: <first error line>". Only repeats of an identical line are dropped.
// - RaShaderSM.fx contains a bare FOOBAR identifier on purpose to make a profile uncompilable
//   (PSVERSION == 13 && ATI, and NVIDIA with shadows below ps_2_0); the effect loader then moves on
//   to the next profile. The legacy compiler sees the same source and fails the same way, so its
//   retry is skipped.
// - failState().dead holds effects whose every profile failed; EffectManager::getEffect does not
//   build them again until the next effect reset. failState().legacyFirst holds
//   (family, profile) pairs that d3dx9_43 refused with a compatibility error while d3dx9_31 built
//   them; later permutations of that family try d3dx9_31 first for that profile.
//
// Only the Windows renderer uses the memory; the macOS and Linux builds call straight through.

#ifndef BF2_RENDDX9_D3DXCOMPILE_H
#define BF2_RENDDX9_D3DXCOMPILE_H

#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <set>
#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace d3dxcompile {

// D3DXSHADER_USE_LEGACY_D3DX9_31_DLL of the June 2010 SDK; not in the April 2005 subset headers.
const DWORD kUseLegacyD3dx9_31 = 0x10000;

// The compiler that produced (or refused) a result.
enum Compiler
{
    CompilerNone = 0,
    Compiler43   = 1,
    Compiler31   = 2
};

inline const char* compilerName(int compiler)
{
    return compiler == Compiler43 ? "d3dx9_43" : compiler == Compiler31 ? "d3dx9_31" : "none";
}

// Distinct [SHADERFAIL] lines written before the log stops listing them.
const unsigned int kMaxFailLines = 20000;

// What the effect manager remembers about failed builds. Main thread only.
struct FailState
{
    std::set<std::string> dead;         // lowercase effect names without a built effect
    std::set<std::string> legacyFirst;  // "<family>|<vs>/<ps>"
    std::set<std::string> logged;       // keys of the lines already written
    unsigned int          deadCount;    // dead effects logged since the start
    unsigned int          lines;        // distinct failure lines written
    bool                  capped;
    bool                  warmupProbe;  // warm-up: compileEffect only builds permutations without a fresh .cfx
    bool                  warmupDone;   // the level-load warm-up has finished; later compiles are misses
    unsigned int          warmupMisses; // permutations compiled outside the warm-up
    std::set<std::string> missLogged;
    FailState() : deadCount(0), lines(0), capped(false), warmupProbe(false), warmupDone(false),
                  warmupMisses(0) {}
};

inline FailState& failState()
{
    static FailState state;
    return state;
}

// BF2_SHADER_FAILCACHE=0 restores the earlier behaviour: failed effects are rebuilt on every
// request, the legacy retry always runs and no profile hints are used. Windows renderer only.
inline bool failCacheEnabled()
{
#if defined(_WIN32)
    static int enabled = -1;
    if (enabled < 0)
    {
        const char* const value = getenv("BF2_SHADER_FAILCACHE");
        enabled = (value && value[0] == '0') ? 0 : 1;
    }
    return enabled != 0;
#else
    return false;
#endif
}

// BF2_SHADER_WARMUP=0 turns off the level-load shader cache warm-up (EffectManager::warmShaderCache).
inline bool warmupEnabled()
{
#if defined(_WIN32)
    static int enabled = -1;
    if (enabled < 0)
    {
        const char* const value = getenv("BF2_SHADER_WARMUP");
        enabled = (value && value[0] == '0') ? 0 : 1;
    }
    return enabled != 0;
#else
    return false;
#endif
}

// BF2_SHADER_31_FALLBACK=0 turns off the d3dx9_31-only compile of Ra permutations and the rescue of
// a failed CompileEffect on d3dx9_31 (the behaviour before this change). Windows renderer only.
inline bool legacy31Enabled()
{
#if defined(_WIN32)
    static int enabled = -1;
    if (enabled < 0)
    {
        const char* const value = getenv("BF2_SHADER_31_FALLBACK");
        enabled = (value && value[0] == '0') ? 0 : 1;
    }
    return enabled != 0;
#else
    return false;
#endif
}

// The effect and profile being built, set by EffectManager::compileEffect around each attempt.
struct AttemptContext
{
    std::string name;               // effect or permutation; empty outside a build
    std::string profile;            // "vs_1_1/ps_1_4"
    bool        preferLegacy;       // in: try d3dx9_31 first (profile hint)
    bool        legacyOnly;         // in: compile on d3dx9_31 only (Ra permutations)
    int         lastCompiler;       // out: the compiler that made the last compiler object
    bool        legacyAfterCompat;  // out: d3dx9_43 refused with a compatibility error, d3dx9_31 built it
    AttemptContext() : preferLegacy(false), legacyOnly(false), lastCompiler(CompilerNone),
                       legacyAfterCompat(false) {}
};

inline AttemptContext& attemptContext()
{
    static AttemptContext context;
    return context;
}

inline void releaseAndClear(ID3DXBuffer** buffer)
{
    if (buffer && *buffer)
    {
        (*buffer)->Release();
        *buffer = 0;
    }
}

// Copies the first error line of a compiler message into out; the buffer often starts with warnings.
inline void firstErrorLine(ID3DXBuffer* errors, char* out, size_t size)
{
    const char* const none = "(no error text)";
    size_t length = 0;
    while (none[length] && length + 1 < size)
    {
        out[length] = none[length];
        ++length;
    }
    out[length] = 0;
    if (!errors || !errors->GetBufferPointer())
        return;

    const char* text = static_cast<const char*>(errors->GetBufferPointer());
    const char* const error = strstr(text, "error");
    if (error)
    {
        const char* start = error;
        while (start > text && start[-1] != '\n')
            --start;
        text = start;
    }
    length = 0;
    while (length + 1 < size && text[length] && text[length] != '\r' && text[length] != '\n')
    {
        out[length] = text[length];
        ++length;
    }
    if (length)
        out[length] = 0;
}

// A shader that fails on purpose: its source names an undefined identifier for a profile it does
// not want built.
inline bool isDeliberateFailure(const char* line)
{
    return line && strstr(line, "'FOOBAR'") != 0;
}

// Errors that only the June 2010 compiler gives and the d3dx9_31 compiler accepts: ps_1_x targets,
// half globals in vs_1_1, and the HLSL keyword "point" used as an identifier.
inline bool isCompatibilityError(const char* line)
{
    return line && (strstr(line, "X3539") != 0 || strstr(line, "X3650") != 0
                    || strstr(line, "X3025") != 0
                    || strstr(line, "unexpected token 'point'") != 0);
}

// Writes one [SHADERFAIL] line. Identical lines are written once.
inline void logShaderFail(const char* name, const char* profile, const char* stage, int compiler,
                          HRESULT hr, ID3DXBuffer* errors)
{
    char line[200];
    firstErrorLine(errors, line, sizeof(line));

    char hrText[16];
    ::snprintf(hrText, sizeof(hrText), "%08X", static_cast<unsigned int>(hr));
    std::string key(name ? name : "");
    key += '|';
    key += profile ? profile : "";
    key += '|';
    key += stage;
    key += '|';
    key += compilerName(compiler);
    key += '|';
    key += hrText;
    key += '|';
    key += line;

    FailState& state = failState();
    if (!state.logged.insert(key).second)
        return;
    if (state.lines >= kMaxFailLines)
    {
        if (!state.capped)
        {
            state.capped = true;
            ::renddx9abi::logf("[SHADERFAIL] more than %u distinct failure lines; the rest is not listed",
                               kMaxFailLines);
        }
        return;
    }
    ++state.lines;
    ::renddx9abi::logf("[SHADERFAIL] %s [%s] %s on %s hr=0x%08X%s: %s", name ? name : "(none)",
                       profile ? profile : "", stage, compilerName(compiler),
                       static_cast<unsigned int>(hr),
                       isDeliberateFailure(line) ? " (deliberate: the source rejects this profile)" : "",
                       line);
}

// Same, for the effect and profile in attemptContext().
inline void logShaderFailInContext(const char* stage, int compiler, HRESULT hr, ID3DXBuffer* errors)
{
    const AttemptContext& context = attemptContext();
    logShaderFail(context.name.c_str(), context.profile.c_str(), stage, compiler, hr, errors);
}

// Logs one successful fallback. The first 25 are logged in full, then every 100th as a count.
inline void logLegacyFallback(const char* label, const char* firstLine)
{
    static unsigned int s_fallbacks = 0;
    ++s_fallbacks;
    if (s_fallbacks > 25 && (s_fallbacks % 100) != 0)
        return;
    ::renddx9abi::logf("[OpenBF2 d3dx9_43] %s: June 2010 compiler refused, compiled with d3dx9_31 "
                       "(fallback %u): %s", label ? label : "(effect)", s_fallbacks,
                       firstLine ? firstLine : "");
}

// Creates an effect compiler: the June 2010 compiler, or the legacy d3dx9_31 compiler when it
// refuses (or first, when attemptContext().preferLegacy is set). Arguments and result as
// D3DXCreateEffectCompiler; errorsOut receives the errors of the attempt that is returned, and
// attemptContext().lastCompiler the compiler of a successful result.
inline HRESULT createEffectCompiler(LPCSTR source, UINT sourceLength, const D3DXMACRO* defines,
                                    LPD3DXINCLUDE include, DWORD flags,
                                    LPD3DXEFFECTCOMPILER* compilerOut, LPD3DXBUFFER* errorsOut,
                                    const char* label)
{
#if defined(_WIN32)
    AttemptContext& context = attemptContext();
    context.lastCompiler = CompilerNone;
    context.legacyAfterCompat = false;
    const char* const name = context.name.empty() ? (label ? label : "(effect)")
                                                  : context.name.c_str();
    const char* const profile = context.profile.c_str();

    // [CHOSEN, not recovered] legacyOnly: Ra permutations include RaCommon.fx, whose half global
    // d3dx9_43 refuses at CompileEffect (X3650), so they never go through d3dx9_43's compiler.
    const bool legacyOnly = context.legacyOnly && legacy31Enabled();
    bool triedLegacy = false;
    if (context.preferLegacy || legacyOnly)
    {
        triedLegacy = true;
        ID3DXBuffer* legacyErrors = 0;
        const HRESULT legacyHr = D3DXCreateEffectCompiler(source, sourceLength, defines, include,
                                                          flags | kUseLegacyD3dx9_31, compilerOut,
                                                          &legacyErrors);
        if (SUCCEEDED(legacyHr))
        {
            context.lastCompiler = Compiler31;
            if (errorsOut)
                *errorsOut = legacyErrors;
            else
                releaseAndClear(&legacyErrors);
            return legacyHr;
        }
        logShaderFail(name, profile, "CreateEffectCompiler", Compiler31, legacyHr, legacyErrors);
        if (compilerOut && *compilerOut)
        {
            (*compilerOut)->Release();
            *compilerOut = 0;
        }
        if (legacyOnly)
        {
            if (errorsOut)
                *errorsOut = legacyErrors;
            else
                releaseAndClear(&legacyErrors);
            return legacyHr;
        }
        releaseAndClear(&legacyErrors);
    }

    ID3DXBuffer* firstErrors = 0;
    HRESULT hr = D3DXCreateEffectCompiler(source, sourceLength, defines, include, flags,
                                          compilerOut, &firstErrors);
    if (SUCCEEDED(hr))
    {
        context.lastCompiler = Compiler43;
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
    logShaderFail(name, profile, "CreateEffectCompiler", Compiler43, hr, firstErrors);

    char firstLine[200];
    firstErrorLine(firstErrors, firstLine, sizeof(firstLine));

    // A deliberate FOOBAR fails on the legacy compiler too, and a legacy attempt already made has
    // nothing left to retry: hand back the errors of the June 2010 attempt.
    if (triedLegacy || (failCacheEnabled() && isDeliberateFailure(firstLine)))
    {
        if (errorsOut)
            *errorsOut = firstErrors;
        else
            releaseAndClear(&firstErrors);
        return hr;
    }

    const HRESULT legacyHr = D3DXCreateEffectCompiler(source, sourceLength, defines, include,
                                                      flags | kUseLegacyD3dx9_31, compilerOut,
                                                      errorsOut);
    if (SUCCEEDED(legacyHr))
    {
        context.lastCompiler = Compiler31;
        context.legacyAfterCompat = isCompatibilityError(firstLine);
        logLegacyFallback(name, firstLine);
    }
    else
    {
        logShaderFail(name, profile, "CreateEffectCompiler", Compiler31, legacyHr,
                      errorsOut ? *errorsOut : 0);
    }
    releaseAndClear(&firstErrors);
    return legacyHr;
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
                                          LPD3DXBUFFER* errorsOut, const char* label = 0)
{
#if defined(_WIN32)
    const HRESULT hr = D3DXCreateEffectCompiler(source, sourceLength, defines, include,
                                                flags | kUseLegacyD3dx9_31, compilerOut, errorsOut);
    if (FAILED(hr))
        logShaderFail(label ? label : "(dfx effect)", "", "CreateEffectCompiler", Compiler31, hr,
                      errorsOut ? *errorsOut : 0);
    return hr;
#else
    (void)label;
    return D3DXCreateEffectCompiler(source, sourceLength, defines, include, flags, compilerOut,
                                    errorsOut);
#endif
}

// [CHOSEN, not recovered] Rescue of a CompileEffect that d3dx9_43 refused: the same source is
// compiled again on the legacy compiler. Returns the CompileEffect result of that second attempt
// (blobOut and errorsOut as ID3DXEffectCompiler::CompileEffect). firstLine is the first error line
// of the refused attempt. A compatibility error there makes the caller remember the profile
// (attemptContext().legacyAfterCompat); a deliberate FOOBAR is not retried.
inline HRESULT rescueCompileOnLegacy(LPCSTR source, UINT sourceLength, const D3DXMACRO* defines,
                                     LPD3DXINCLUDE include, DWORD flags, DWORD compileFlags,
                                     LPD3DXBUFFER* blobOut, LPD3DXBUFFER* errorsOut,
                                     const char* firstLine)
{
#if defined(_WIN32)
    AttemptContext& context = attemptContext();
    const HRESULT notAttempted = E_FAIL;
    if (!legacy31Enabled() || isDeliberateFailure(firstLine))
        return notAttempted;

    ID3DXEffectCompiler* compiler = 0;
    ID3DXBuffer* createErrors = 0;
    HRESULT hr = D3DXCreateEffectCompiler(source, sourceLength, defines, include,
                                          flags | kUseLegacyD3dx9_31, &compiler, &createErrors);
    if (FAILED(hr))
    {
        logShaderFail(context.name.c_str(), context.profile.c_str(), "CreateEffectCompiler",
                      Compiler31, hr, createErrors);
        releaseAndClear(&createErrors);
        if (compiler)
            compiler->Release();
        return hr;
    }
    releaseAndClear(&createErrors);

    ID3DXBuffer* legacyErrors = 0;
    hr = compiler->CompileEffect(compileFlags, blobOut, &legacyErrors);
    compiler->Release();
    if (FAILED(hr))
    {
        logShaderFail(context.name.c_str(), context.profile.c_str(), "CompileEffect", Compiler31, hr,
                      legacyErrors);
        if (errorsOut)
            *errorsOut = legacyErrors;
        else
            releaseAndClear(&legacyErrors);
        return hr;
    }
    releaseAndClear(&legacyErrors);

    context.lastCompiler = Compiler31;
    context.legacyAfterCompat = isCompatibilityError(firstLine);
    static unsigned int s_rescued = 0;
    ++s_rescued;
    if (s_rescued <= 25 || (s_rescued % 100) == 0)
        ::renddx9abi::logf("[SHADERFAIL] %s [%s] CompileEffect rescued by d3dx9_31 (rescue %u): %s",
                           context.name.c_str(), context.profile.c_str(), s_rescued,
                           firstLine ? firstLine : "");
    return hr;
#else
    (void)source; (void)sourceLength; (void)defines; (void)include; (void)flags;
    (void)compileFlags; (void)blobOut; (void)errorsOut; (void)firstLine;
    return static_cast<HRESULT>(-1);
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
    char firstLine[200];
    firstErrorLine(firstErrors, firstLine, sizeof(firstLine));
    logShaderFail(label, "", "CreateEffect", Compiler43, hr, firstErrors);
    releaseAndClear(&firstErrors);

    ID3DXEffectCompiler* compiler = 0;
    hr = D3DXCreateEffectCompiler(static_cast<LPCSTR>(source), sourceLength, defines, include,
                                  flags | kUseLegacyD3dx9_31, &compiler, errorsOut);
    if (FAILED(hr))
    {
        logShaderFail(label, "", "CreateEffectCompiler", Compiler31, hr, errorsOut ? *errorsOut : 0);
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
        logShaderFail(label, "", "CompileEffect", Compiler31, hr, errorsOut ? *errorsOut : 0);
        releaseAndClear(&binary);
        return hr;
    }
    if (errorsOut)
        releaseAndClear(errorsOut);

    hr = D3DXCreateEffect(device, binary->GetBufferPointer(), binary->GetBufferSize(), defines,
                          include, flags, pool, effectOut, errorsOut);
    binary->Release();
    if (FAILED(hr))
        logShaderFail(label, "", "CreateEffect (built by d3dx9_31)", Compiler43, hr,
                      errorsOut ? *errorsOut : 0);
    else
        logLegacyFallback(label, firstLine);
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
