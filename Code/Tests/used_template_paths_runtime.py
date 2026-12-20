#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Exercise script-path collection without an engine.

Expectations: BF2.exe 0x7345F0, dedicated PE 0x6F39E0, ELF 0x832BE60.
"""
import argparse
from pathlib import Path
import signal
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    source = (root / 'Code/BF2/Scene/Object/ToolObject/ObjectTemplateAdm.cpp').read_text()
    start = source.index('bool ObjectTemplateAdm::saveAllUsedTemplates(')
    end = source.index('// ELF 0x083309C0', start)
    prelude = r'''
#include <cassert>
#include <cctype>
#include <string>
#include <vector>
static bool openOK = true;
static std::vector<std::string> calls, paths;
static int compareIgnoreCase(const std::string& a, const std::string& b, int n) {
    for (int i=0; i<n; ++i) {
        const int x = i<int(a.size()) ? std::tolower((unsigned char)a[i]) : 0;
        const int y = i<int(b.size()) ? std::tolower((unsigned char)b[i]) : 0;
        if (x!=y || !x || !y) return x-y;
    }
    return 0;
}
static bool equalsIgnoreCase(const std::string& a, const std::string& b) {
    return a.size()==b.size() && compareIgnoreCase(a,b,int(a.size()))==0;
}
namespace io {
enum FileMode { Mode }; enum FileAccess { Access };
struct File {
    bool open(const std::string& p, FileMode m, FileAccess a, int f) {
        assert(p=="output.con" && int(m)==0 && int(a)==2 && f==0);
        calls.push_back("open"); return openOK;
    }
    void write(const std::string& text) { calls.push_back(text); }
};
struct INetworkableInfo { std::string name; const std::string& getName() const { return name; } };
struct INetworkableInfoManager {
    std::vector<INetworkableInfo*> values;
    const std::vector<INetworkableInfo*>& getAllUsedTemplates() {
        calls.push_back("network"); return values;
    }
    const std::string& getWorkingFolderAndFile(const std::string& n) { return n; }
};
static INetworkableInfoManager* networkableInfoManager;
}
namespace world {
struct IObjectTemplate { std::string name; const std::string& getName() const { return name; } };
struct Manager {
    std::vector<const IObjectTemplate*> values;
    void (*afterGet)() = nullptr;
    virtual void getAllUsedTemplates(std::vector<const IObjectTemplate*>& out) {
        calls.push_back("object"); assert(out.capacity()>=2000); out=values;
        if (afterGet) afterGet();
    }
    virtual const std::string& getWorkingFolderAndFile(const std::string& n) { return n; }
};
static Manager* objectTemplateManager;
}
namespace geom {
struct IGeometryTemplateManager {
    std::vector<unsigned> values;
    virtual const std::vector<unsigned>& slot_0x2C() { calls.push_back("geometry"); return values; }
    const std::string& slot_0x30(unsigned i) { return paths.at(i); }
};
}
static geom::IGeometryTemplateManager* g_geometryTemplateManager;
static void addFile(const std::string& path, io::File&) { calls.push_back(path); }
struct ObjectTemplateAdm { bool saveAllUsedTemplates(const std::string&) const; };
'''
    checks = r'''
int main() {
    ObjectTemplateAdm adm;
    openOK=false;
    assert(!adm.saveAllUsedTemplates("output.con"));
    assert(calls==std::vector<std::string>{"open"});
    openOK=true; calls.clear();
    world::IObjectTemplate a{"Objects/A.con"}, b{"objects/b.con"}, duplicate{"OBJECTS/a.CON"},
        ignored{"levels/a.con"}, empty{""};
    world::Manager objects; objects.values={&a,&b,&duplicate,&ignored,&empty};
    world::objectTemplateManager=&objects;
    objects.afterGet=[]() { world::objectTemplateManager=nullptr; };
    paths={"", "objects/A.con", "objects/c.con", "terrain/c.con"};
    geom::IGeometryTemplateManager geometry; geometry.values={0,1,2,3};
    g_geometryTemplateManager=&geometry;
    io::INetworkableInfo one{"objects/C.con"}, two{"Objects/d.con"};
    io::INetworkableInfoManager infos; infos.values={nullptr,&one,&two};
    io::networkableInfoManager=&infos;
    assert(adm.saveAllUsedTemplates("output.con"));
    assert((calls==std::vector<std::string>{"open","object","geometry","network",
        "Objects/A.con","objects/b.con","objects/c.con","Objects/d.con",
        "console.workingPath \"\"\r\n"}));
}
'''
    with tempfile.TemporaryDirectory(prefix='used-templates-', dir=args.build) as temp:
        cpp, exe = Path(temp) / 'check.cpp', Path(temp) / 'check'
        cpp.write_text(prelude + source[start:end] + checks)
        for dedicated in (0, 1):
            subprocess.run(['clang++', '-std=c++14', '-O2', '-DDEDICATED=' + str(dedicated),
                            '-include', str(root / 'Code/BF2/Core/BuildConfig.h'),
                            str(cpp), '-o', str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True)
            if dedicated:
                assert result.returncode in (-signal.SIGSEGV, -signal.SIGBUS), result
            else:
                assert result.returncode == 0, result.stderr.decode()
    print('PASS: ordered script paths, case-insensitive uniqueness, open refusal and dedicated null dispatch')


if __name__ == '__main__':
    main()
