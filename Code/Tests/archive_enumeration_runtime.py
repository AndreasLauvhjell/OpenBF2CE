#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay archive enumeration with counting OS APIs.

Expectations: BF2.exe 0x734970, dedicated PE 0x6F3D80, ELF 0x8333090.
No filesystem, engine, socket or device is opened by the fixture executable.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    text = (root / 'Code/BF2/Scene/Object/ToolObject/ObjectTemplateAdm.cpp').read_text()
    start = text.index('int ObjectTemplateAdm::addArchiveFiles(')
    end = text.index('// ELF 0x08329BD0', start)
    prelude = r'''
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#if defined(TEST_WINDOWS_ARM)
#define _WIN32 1
#endif
using HANDLE = int;
const HANDLE INVALID_HANDLE_VALUE = -1;
const unsigned FILE_ATTRIBUTE_DIRECTORY = 16;
struct WIN32_FIND_DATAA { unsigned dwFileAttributes; char cFileName[260]; };
struct Entry { unsigned flags; const char* name; };
struct Search { std::vector<Entry> entries; unsigned at = 0; };
static std::map<int, Search> searches;
static std::vector<std::string> requests;
static void assign(WIN32_FIND_DATAA* out, const Entry& entry) {
    out->dwFileAttributes=entry.flags; std::strcpy(out->cFileName,entry.name);
}
static HANDLE FindFirstFileA(const char* pattern, WIN32_FIND_DATAA* out) {
    requests.push_back(pattern);
    Search search;
    if (std::string(pattern)=="root/*")
        search.entries={{0,"first"},{16,"."},{16,".."},{16,".hidden"},{16,"child"},{0,"last"}};
    else if (std::string(pattern)=="root/child/*") search.entries={{0,"nested"}};
    else return INVALID_HANDLE_VALUE;
    const int handle=int(searches.size()); searches[handle]=search;
    assign(out,search.entries[0]); return handle;
}
static bool FindNextFileA(HANDLE h, WIN32_FIND_DATAA* out) {
    Search& s=searches.at(h);
    if (++s.at==s.entries.size()) return false;
    assign(out,s.entries[s.at]); return true;
}
struct dirent { char d_name[260]; };
struct DIR { Search search; dirent entry; std::string path; };
struct stat { unsigned st_mode; };
#define S_ISDIR(mode) ((mode)==16)
static std::vector<std::string> closed;
static DIR* opendir(const char* path) {
    requests.push_back(path);
    DIR* d = new DIR;
    d->path=path;
    if (d->path=="root/")
        d->search.entries={{0,"first"},{16,"."},{16,".."},{16,".hidden"},{16,"child"},{0,"last"},{0,".file"}};
    else if (d->path=="root/child/") d->search.entries={{0,"nested"}};
    else { delete d; return nullptr; }
    return d;
}
static dirent* readdir(DIR* d) {
    if (d->search.at==d->search.entries.size()) return nullptr;
    std::strcpy(d->entry.d_name,d->search.entries[d->search.at++].name);
    return &d->entry;
}
static int stat(const char* path, struct stat* out) {
    const std::string p=path;
    out->st_mode=(p=="root/." || p=="root/.." || p=="root/.hidden" || p=="root/child") ? 16 : 0;
    return 0;
}
static int closedir(DIR* d) { closed.push_back(d->path); delete d; return 0; }
struct ObjectTemplateAdm {
    int addArchiveFiles(const std::string&,std::vector<std::string>&,bool);
};
'''
    checks = r'''
int main() {
    ObjectTemplateAdm adm;
    std::vector<std::string> files={"existing"};
#if defined(_WIN32)
    assert(adm.addArchiveFiles("root/",files,true)==4);
    assert((files==std::vector<std::string>{"existing","root/first","root/child/nested","root/last"}));
    assert((requests==std::vector<std::string>{"root/*","root/child/*"}));
    assert(searches.size()==2); // Both original PEs omit FindClose.
    requests.clear(); searches.clear(); files={"existing"};
    assert(adm.addArchiveFiles("root/",files,false)==3);
    assert((files==std::vector<std::string>{"existing","root/first","root/last"}));
    assert(requests.size()==1);
    assert(adm.addArchiveFiles("missing/",files,true)==3);
    assert(files.size()==3 && searches.size()==1);
#elif !DEDICATED
    assert(adm.addArchiveFiles("root/",files,true)==5);
    assert((files==std::vector<std::string>{"existing","root/first","root/child/nested","root/last","root/.file"}));
    assert((requests==std::vector<std::string>{"root/","root/child/"}));
    assert((closed==std::vector<std::string>{"root/child/","root/"}));
    requests.clear(); closed.clear(); files={"existing"};
    assert(adm.addArchiveFiles("root/",files,false)==4);
    assert((files==std::vector<std::string>{"existing","root/first","root/last","root/.file"}));
    assert(requests.size()==1 && closed==std::vector<std::string>{"root/"});
    assert(adm.addArchiveFiles("missing/",files,true)==4);
    assert(files.size()==4 && closed.size()==1);
#else
    assert(adm.addArchiveFiles("root/",files,true)==0);
    assert(files==std::vector<std::string>{"existing"});
    assert(requests.empty() && searches.empty());
#endif
}
'''
    with tempfile.TemporaryDirectory(prefix='archive-enumeration-', dir=args.build) as temp:
        cpp, exe = Path(temp) / 'check.cpp', Path(temp) / 'check'
        cpp.write_text(prelude + text[start:end] + checks)
        for windows in (False, True):
            for dedicated in (0, 1):
                subprocess.run(['clang++', '-std=c++14', '-O2',
                                '-DDEDICATED=' + str(dedicated), '-include',
                                str(root / 'Code/BF2/Core/BuildConfig.h'),
                                *(['-DTEST_WINDOWS_ARM'] if windows else []),
                                str(cpp), '-o', str(exe)], check=True)
                subprocess.run([str(exe)], check=True)
    print('PASS: Windows/POSIX client archive traversal/order/count, dot directories/files, recursion gate, handle closing and ELF server no-op')


if __name__ == '__main__':
    main()
