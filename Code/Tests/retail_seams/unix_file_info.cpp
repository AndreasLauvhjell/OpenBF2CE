// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/IO/File/UnixFileSystem.cpp"
#include "unix_file_info.h"

namespace retail_seam {
void buildFileInfo(dice::hfe::io::FileInfo* info, const struct stat* status)
{ ::buildFileInfo(info, status); }
}
