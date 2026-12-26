// [CHOSEN, not recovered] Shader compile ahead of the level-load warm-up (DX11/DX12 layer, Windows renderer only).
//
// EffectManager::warmShaderCache builds about 1330 effects one after the other. With a new shader text nearly all of that
// time is D3DCompile on one core. Here the same effects are built first, on several threads of the lowest priority, which
// write the shaders to the shader store (<game>\dx11-shader-cache or dx12-shader-cache). The effect files (.cfx) are
// written on the calling thread, so the loop of the warm-up finds an effect finished and goes on.
//
// BF2_SHADER_THREADS=N sets the number of threads, 0 to 6. 0 = the warm-up works alone, as before. Without the variable it
// is all logical processors but one, at most six (LinkAhead.h, shaderThreads).
//
// Division of work:
// - The calling thread reads the effect files, because the file manager and the MetaFx objects of the engine belong to it.
//   It also writes the .cfx files.
// - The threads run the preprocessor and bf2fx::build with a backend of their own: parse, D3DCompile, write. Two threads
//   never compile the same shader (compileSm5). They also link the pixel shaders the way earlier games drew them.
// - Include files are read once, through the include handler of the engine, which belongs to the calling thread too. An
//   effect that needs a file nobody has read yet goes back to the calling thread, which runs the preprocessor itself.
// - The text is made as Platform/Gfx11/d9/D9EffectCompile.inc makes it, and the store is addressed by a hash of the text. If
//   the two ever differ, the entries made here are not found and the loop compiles as before: slower, never wrong.
// - A text that does not build is dropped without a word. The loop meets the same fault and reports it.
//
// Nothing of this runs on after finish(): a level change, a device reset or the end of the game never meets a thread of it.
//
// BF2_SHADER_FIRST=1: the level load builds only the effects that a game on this computer has asked for (used.txt in the
// shader store, about a quarter of all). The other effects are built while the game runs, by BF2_SHADER_LATER threads of idle
// priority. Those threads have the whole text of an effect and touch nothing of the engine; their shaders go to the store and
// no .cfx file is written. An effect that is needed before its turn is built on demand, as without a warm-up. rest.txt in the
// store names the ones that are done, so a later level load passes over them.
#ifndef BF2_RENDDX9_RA_SHADERPRECOMPILE_H
#define BF2_RENDDX9_RA_SHADERPRECOMPILE_H

#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include <cstddef>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

class ShaderPrecompile
{
public:
    /// Writes one compiled effect to its .cfx file. Called on the thread that calls add() and finish().
    typedef std::function<void(const std::string& path, const std::string& effect)> Writer;
    /// Called a few times each second on the same thread while add() and finish() run. `open` effects are not ready yet.
    typedef std::function<void(unsigned int open)> Progress;

    /// 0 also when the layer does not render or has no shader store.
    static unsigned int threadCount();

    /// Starts the threads. `include` is the include handler of the engine; it is only called on the calling thread.
    ShaderPrecompile(unsigned int threads, ID3DXInclude* include, const Writer& writer, const Progress& progress = Progress());
    /// Waits until every text is built.
    ~ShaderPrecompile();

    /// Hands one effect to the threads (source and macros are copied). `path` is its .cfx file, empty for none. With a `rest`
    /// number (restId) only the text is made here; restStart() then builds it while the game runs.
    void add(const char* source, std::size_t size, const D3DXMACRO* macros, const std::string& path,
             unsigned long long rest = 0);
    /// The same for an effect whose include handler wants to know the parent of a file (ShaderManager): the text is made at once, on the
    /// calling thread, and no .cfx file is written. False when the text cannot be made.
    bool addNow(const char* source, std::size_t size, const D3DXMACRO* macros, ID3DXInclude* include);
    /// Waits until every text is built and written, and ends the threads. The window keeps answering.
    void finish();

    unsigned int built() const;    // texts whose shaders are all in the store
    unsigned int dropped() const;  // texts that did not preprocess or build; the warm-up loop reports them
    unsigned int linked() const;   // pixel shaders linked for a known draw state
    unsigned int known() const;    // effects whose shaders are in the pack of the mod or in the store already (built.txt): only their text was made
    unsigned int putBack() const;  // effects that went to the end of the queue because another thread had one of their shaders

    /// Effects that an earlier game compiled during play because the warm-up did not know them (effects.txt in the shader
    /// store, one name per line). remember() adds one.
    static std::vector<std::string> remembered();
    static void remember(const std::string& name);

    /// BF2_SHADER_FIRST (see above). Off without shader threads, without BF2_SHADER_LATER threads and in a 32-bit game.
    static bool firstOnly();
    /// The effects a game on this computer has asked for (used.txt). noteUsed() adds one; the names need one form.
    static std::set<std::string> used();
    static void noteUsed(const std::string& name);
    /// The number of an effect that is left for later: its .cfx path and the content number of the shader files. Never 0.
    static unsigned long long restId(const std::string& path, unsigned long long content);
    /// True when an earlier game or level has built it.
    static bool restDone(unsigned long long id);
    /// After finish(): starts the threads for the effects left for later. Returns their number.
    unsigned int restStart();
    /// Drops what waits; the threads end after the effect they work on. Does not wait for them.
    static void restStop();
    /// The level load needed an effect that nobody had built. After a few of these used.txt does not know this level: all that waits is then
    /// built at once, on the shader threads, and this returns their number when they are done, else 0. Main thread. After restLevelRuns() it does nothing: a game that runs is not stopped.
    static unsigned int restMiss();
    static void restLevelRuns();

private:
    ShaderPrecompile(const ShaderPrecompile&);
    ShaderPrecompile& operator=(const ShaderPrecompile&);

    struct Pool;
    Pool* m_pool;
};

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
