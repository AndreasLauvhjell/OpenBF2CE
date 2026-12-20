#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay the watchdog without starting an engine.

The PE 0x403A00/0x402960 and ELF 0x812E810 instructions establish lock order,
first-sample exemption, the 30000 ms sleep argument, and the stalled-heartbeat fault.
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
    text = (root / 'Code/BF2/Game/Main/BF2Engine.cpp').read_text()
    begin = text.index('void CheckServerAliveThread::run()')
    end = text.index('// File-scope helpers', begin)
    body = text[begin:end]
    prelude = r'''
#include <cassert>
#include <cstring>
struct Mutex {
    bool held = false;
    void lock() { assert(!held); held = true; }
    void unlock() { assert(held); held = false; }
};
struct BF2Engine {
    Mutex mutex1, mutex2;
    bool byteC4 = false;
    int touched = 0;
    int getTouchedServerCount() {
        assert(!mutex1.held && mutex2.held);
        return touched;
    }
};
struct CheckServerAliveThread {
    int m_lastTouchedCount = 0;
    bool m_firstCheck = true;
    BF2Engine* m_engine;
    void run();
};
static BF2Engine engine;
static bool stalled, debugger;
static int sleeps;
static bool IsDebuggerPresent() { return debugger; }
struct System {
    void sleep(int ms) {
        assert(ms == 30000 && !engine.mutex1.held && !engine.mutex2.held);
        ++sleeps;
        if (!stalled) ++engine.touched;
        if (sleeps == 3) engine.byteC4 = true;
    }
};
static System systemInstance;
static System* g_system = &systemInstance;
'''
    checks = r'''
int main(int argc, char** argv) {
    stalled = argc > 1 && std::strcmp(argv[1], "stalled") == 0;
    debugger = argc > 1 && std::strcmp(argv[1], "debugger") == 0;
    if (debugger) stalled = true;
    CheckServerAliveThread watchdog;
    watchdog.m_engine = &engine;
    watchdog.run();
    assert(sleeps == 3 && !engine.mutex1.held && !engine.mutex2.held);
    assert(!watchdog.m_firstCheck);
    engine.byteC4 = true;
    sleeps = 0;
    watchdog.run();
    assert(sleeps == 0 && !engine.mutex1.held && !engine.mutex2.held);
}
'''
    with tempfile.TemporaryDirectory(prefix='watchdog-', dir=args.build) as temp:
        path = Path(temp)
        cpp, exe = path / 'check.cpp', path / 'check'
        cpp.write_text(prelude + body + checks)
        for windows in (False, True):
            subprocess.run(['clang++', '-std=c++14', '-O2', '-DDEDICATED=0', '-include',
                            str(root / 'Code/BF2/Core/BuildConfig.h'),
                            *(['-D_WIN32'] if windows else []),
                            str(cpp), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
            stopped = subprocess.run([str(exe), 'stalled'], capture_output=True)
            assert stopped.returncode in (-signal.SIGSEGV, -signal.SIGBUS), stopped.returncode
            if windows:
                subprocess.run([str(exe), 'debugger'], check=True)
    print('PASS: watchdog lock order, shutdown, first sample, debugger and stalled-heartbeat fault')


if __name__ == '__main__':
    main()
