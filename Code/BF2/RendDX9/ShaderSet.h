// [CHOSEN, not recovered] Shader sets of a mod, and the name and content check of the folder that holds its compiled effects.
//
// A mod can bring several versions of the game's shaders and use one of them per map. All of them are in one zip that the mod mounts in its
// ClientArchives.con: fileManager.mountArchive ShaderSets_client.zip ShaderSets
// Each folder in the zip is a set: day, night, default, the name of a map, or a name of its own. The files in it have the names of the stock
// files (RaCommon.fx, TerrainShader.fx ...). Set on: openbf2.gfx.useModShaders 1 in <mod>/settings/openbf2-clientsettings.con.
//
// One set is chosen when a level loads. The first one in this list that the zip has:
//   1. the set that the map names in its .desc: <shaderset>name</shaderset>. No element or an empty one: go on
//   2. a set with the name of the map (for a map of another mod, whose .desc this mod does not own)
//   3. night or day, after <isnightmap>
//   4. default
//   5. none: the bf2 or xpack shaders, as in retail
// A file that the chosen set does not have comes from step 5, never from another set. So a set can hold a few files only.
//
// The zip is mounted all the time, also on a client without this code. The archive check of a server therefore gives the same answer on every
// map, and it covers the sets. The switch and the .desc are loose files that no check reads.
#ifndef BF2_RENDDX9_SHADERSET_H
#define BF2_RENDDX9_SHADERSET_H

#include "../../RendDX9Abi/HostFileAbi.h"
#include <list>
#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace shaderset {

/// openbf2.gfx.useModShaders. Read when a level loads. Off by default: only the stock shaders are used.
bool enabled();
void setEnabled(bool on);

/// Chooses the set for a level. Call it after the shader archive of the level is mounted, with `archiveChanged` true when it is another one than
/// before. Returns true when the game sees other shader files than before, so that every effect must be loaded again.
bool select(const std::string& modDirectory, const std::string& levelName, bool nightMap, bool archiveChanged);

/// True when the chosen set has the file. `path` is a name as the engine uses it: shaders/X or mods/<any>/shaders/X.
bool has(const std::string& path);
/// The file to open for `path`: the one in the chosen set, or `path` itself.
std::string resolve(const std::string& path);
/// Adds the files of the chosen set to a list of the files in shaders/. Names that are in the list already are left out.
void addFiles(std::list< ::dice::hfe::io::FileInfo>& files);

/// While one exists on a thread, resolve() on that thread answers the stock file. For an effect of a set that does not compile.
class Stock
{
public:
    Stock();
    ~Stock();
private:
    Stock(const Stock&);
    Stock& operator=(const Stock&);
};
/// True when an effect that failed can be tried again with the stock files: a set is chosen and no Stock exists on this thread.
bool canUseStock();
/// One log line per level: which effect of the set does not compile.
void reportBroken(const std::string& effect);

/// @HOME@/cache/<mod>/<dx9|dx11|dx12>/<set>/, with a slash at the end. <set> is day or night (bf2 or xpack shaders, with or without files of a set
/// of that name), or the name of the set, with -night on a night map.
std::string cacheFolder();
/// A number over the names and the contents of all shader files that the game sees now. A compiled effect that was made with another number is
/// out of date. Files in a zip have no time stamp, so the time cannot answer that.
unsigned long long contentHash();

} // namespace shaderset
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
