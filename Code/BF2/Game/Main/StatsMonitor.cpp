// Statistics filename helpers from StatsMonitor.cpp; directory placement [INFERRED].
#include "StatsMonitor.h"
#include "../../Core/StringUtil.h"
#include "../../Core/SystemInfo.h"
#include <cctype>

namespace dice { namespace hfe {

// ELF 0x083CF7D0. The original passes the signed char directly to isalnum.
void convertToValidFilename(std::string* filename)
{
    for (std::string::size_type i = 0; i < filename->size(); ++i)
    {
        const char c = (*filename)[i];
        if (!std::isalnum(c) && c != '_' && c != '.' && c != '/' && c != '\\')
            (*filename)[i] = '_';
    }
}

// ELF 0x083CF870. Build 3153 is a literal, not the current process ID or version.
std::string makeFilename(const char* prefix)
{
    std::string filename(prefix);
    filename += formatString("%d", 3153) + "_";
    filename += systemInfo()->getComputerName() + "_";
    filename += systemInfo()->getDateTimeString();
    filename += ".bin";
    convertToValidFilename(&filename);
    return filename;
}

// ELF 0x083CFA30. Retains the same formatting with no extension appended.
std::string makePerfFilename(const char* prefix)
{
    std::string filename(prefix);
    filename += formatString("%d", 3153) + "_";
    filename += systemInfo()->getComputerName() + "_";
    filename += systemInfo()->getDateTimeString();
    convertToValidFilename(&filename);
    return filename;
}

} }
