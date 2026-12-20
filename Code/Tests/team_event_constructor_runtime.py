#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay the production team-event constructors.

Instrument just the player queries and payload writes. BF2.exe 0x5452E0,
dedicated PE 0x5428C0 and ELF 0x80713D0 require local team, remote team,
local ID, remote ID. The two PE makers do not initialize the payload.
No engine startup, devices, sound, content or sockets are used.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    source = (root / 'Code/BF2/Game/GameEvents/FixPlayerTeamEvent.cpp').read_text()
    begin = source.index('FixPlayerTeamEvent::FixPlayerTeamEvent(')
    end = source.index('\n}', begin) + 2
    constructor = source[begin:end]
    header = (root / 'Code/BF2/Game/GameEvents/FixPlayerTeamEvent.h').read_text()
    default = re.search(r'    FixPlayerTeamEvent\(\)[\s\S]*?\{[^}]*\}', header)[0]
    prelude = r'''
#include <cassert>
#include <cstdio>
#include <vector>
static std::vector<int> calls;
// Scaffolding: record writes without reading an unspecified production payload.
struct PayloadByte {
    unsigned char value = 0;
    PayloadByte() = default;
    PayloadByte(unsigned char v) : value(v) { calls.push_back(1000 + v); }
    PayloadByte& operator=(unsigned char v) {
        value = v; calls.push_back(1000 + v); return *this;
    }
};
struct GameEvent { GameEvent() { calls.push_back(0); } };
namespace world {
struct IPlayer {
    int who;
    explicit IPlayer(int id) : who(id) {}
    virtual int getTeam() { calls.push_back(who * 10 + 1); return 256 + who; }
    virtual int getId() { calls.push_back(who * 10 + 2); return 512 + who + 2; }
};
}
struct FixPlayerTeamEvent : GameEvent {
    FixPlayerTeamEvent(world::IPlayer*, world::IPlayer*);
DEFAULT_CONSTRUCTOR
    PayloadByte m_playerTeamId, m_localPlayerTeamId, m_playerId, m_localPlayerId;
};
'''.replace('DEFAULT_CONSTRUCTOR', default)
    checks = r'''
int main() {
    world::IPlayer local(1), remote(2);
    FixPlayerTeamEvent event(&local, &remote);
    assert((calls == std::vector<int>{0,11,1001,21,1002,12,1003,22,1004}));
    assert(event.m_localPlayerTeamId.value == 1 && event.m_playerTeamId.value == 2);
    assert(event.m_localPlayerId.value == 3 && event.m_playerId.value == 4);
    calls.clear();
    FixPlayerTeamEvent alias(&local, &local);
    assert((calls == std::vector<int>{0,11,1001,11,1001,12,1003,12,1003}));
    calls.clear();
    FixPlayerTeamEvent decoded;
    assert((calls == std::vector<int>{0}));
    std::puts("PASS: team-event query/write order, byte narrowing, aliased players and unwritten default payload");
}
'''
    with tempfile.TemporaryDirectory(prefix='team-event-', dir=args.build) as directory:
        cpp, exe = Path(directory) / 'check.cpp', Path(directory) / 'check'
        cpp.write_text(prelude + constructor + checks)
        for dedicated in (0, 1):
            subprocess.run(['clang++', '-std=c++14', '-O2', '-fsanitize=undefined',
                            '-fno-sanitize-recover=all', '-DDEDICATED=' + str(dedicated),
                            '-include', str(root / 'Code/BF2/Core/BuildConfig.h'),
                            str(cpp), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
