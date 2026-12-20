// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include <sys/stat.h>
#include "../../BF2/IO/File/IFileSystem.h"
namespace retail_seam { void buildFileInfo(dice::hfe::io::FileInfo* info, const struct stat* status); }
