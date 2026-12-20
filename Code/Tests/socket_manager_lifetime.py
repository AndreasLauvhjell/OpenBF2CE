#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay the actual Windows lifetime bodies.

No Winsock installation, sockets, engine startup or game content is needed.
The counting API substitutes only WSAStartup/WSACleanup; extracted production
bodies retain their Windows preprocessor arm. Expectations: BF2.exe 0x6C4DA0,
0x6C4DE0, 0x6C4F60 and 0x68F076; dedicated 0x672290/0x6722F0/0x6725B0.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def definition(text, signature):
    start = text.index(signature)
    brace = text.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    source = (root / 'Code/BF2/IO/Network/SocketManager.cpp').read_text()
    bodies = '\n'.join(definition(source, name) for name in (
        'SocketManager::~SocketManager()', 'bool SocketManager::init()',
        'void SocketManager::close()', 'void shutdownSocketManager()'))
    prelude = r'''
#include <cassert>
#include <new>
#define _WIN32 1
#define MAKEWORD(a,b) ((a) | ((b) << 8))
#define LOBYTE(a) ((a) & 255)
#define HIBYTE(a) (((a) >> 8) & 255)
struct WSADATA { unsigned short wVersion; };
static int starts, closes, startupResult, version = 0x101;
static int WSAStartup(unsigned short requested, WSADATA* data) {
    assert(requested == 0x101); ++starts;
    data->wVersion = static_cast<unsigned short>(version); return startupResult;
}
static int WSACleanup() { ++closes; return 0; }
struct SocketManager {
    virtual bool init(); virtual void close(); virtual ~SocketManager();
};
static SocketManager* socketManager;
'''
    checks = r'''
static int virtualCloses, destructions;
struct ObservedManager : SocketManager {
    void close() override { ++virtualCloses; SocketManager::close(); }
    ~ObservedManager() override { ++destructions; }
};
int main() {
    {
        SocketManager manager;
        startupResult = 1;
        assert(!manager.init() && starts == 1 && closes == 0);
        startupResult = 0;
        version = 0x102;
        assert(!manager.init() && starts == 2 && closes == 1);
        version = 0x201;
        assert(!manager.init() && starts == 3 && closes == 2);
        version = 0x101;
        assert(manager.init() && starts == 4 && closes == 2);
        manager.close(); assert(closes == 3);
    }
    assert(closes == 4);
    socketManager = new ObservedManager;
    shutdownSocketManager();
    assert(!socketManager && closes == 5 && virtualCloses == 1 && destructions == 0);
    shutdownSocketManager();
    assert(closes == 5 && virtualCloses == 1);
}
'''
    with tempfile.TemporaryDirectory(prefix='socket-lifetime-', dir=args.build) as temp:
        path = Path(temp)
        cpp, exe = path / 'check.cpp', path / 'check'
        cpp.write_text(prelude + bodies + checks)
        subprocess.run(['clang++', '-std=c++14', str(cpp), '-o', str(exe)], check=True)
        subprocess.run([str(exe.resolve())], check=True)
    print('PASS: Windows startup/version refusal, close, destructor and virtual close/free shutdown')


if __name__ == '__main__':
    main()
