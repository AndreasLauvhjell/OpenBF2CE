#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay the particle destruction bodies.

ELF 0x820CBC0 calls 0x81F9EE0 before manager lookup/removal and Object teardown.
Only the called engine services are replaced; no engine lifecycle or sockets run.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def definition(text, signature):
    start = text.index(signature)
    brace = text.index('{', start)
    depth, end = 1, brace + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    sources = root / 'Code/BF2/Game/Objects/Fx'
    destroy = definition((sources / 'ParticleSystemBase.cpp').read_text(),
                         'void ParticleSystemBase::destroy(bool force)')
    remove = definition((sources / 'EffectBundle.cpp').read_text(),
                        'void EffectBundle::removeParticleSystemInstance(')
    prelude = r'''
#include <cassert>
#include <string>
#include <vector>
static std::vector<int> order;
namespace geom {
struct IParticleSystemInstance {};
struct IParticleSystemManager {
    IParticleSystemInstance* removed = nullptr;
    void removeInstance(IParticleSystemInstance* p) { order.push_back(3); removed = p; }
};
}
static const unsigned int CID_EffectBundleTemplate = 42;
struct ObjectTemplate {
    unsigned int id = CID_EffectBundleTemplate;
    unsigned int getClassID() const { return id; }
};
struct Object {
    Object* m_parent = nullptr;
    ObjectTemplate objectTemplate;
    ObjectTemplate* getTemplate() { return &objectTemplate; }
    bool destroyed = false, forceSeen = false;
    void destroy(bool force) { order.push_back(4); destroyed = true; forceSeen = force; }
};
struct EffectBundle : Object {
    std::vector<geom::IParticleSystemInstance*> m_instances;
    std::vector<unsigned char> m_viewMasks;
    void removeParticleSystemInstance(geom::IParticleSystemInstance*);
};
struct ParticleSystemBase : Object {
    geom::IParticleSystemInstance* m_instance = nullptr;
    void destroy(bool);
};
struct ClassManager {
    geom::IParticleSystemManager* manager = nullptr;
    EffectBundle* parent = nullptr;
    size_t expected = 0;
    void* getSingleton(const std::string& name) {
        assert(name == "ParticleSystemManager");
        if (parent) assert(parent->m_instances.size() == expected);
        order.push_back(2);
        return manager;
    }
};
static ClassManager classes;
static ClassManager* classManager = &classes;
'''
    checks = r'''
int main() {
    geom::IParticleSystemInstance first, second;
    geom::IParticleSystemManager manager;
    EffectBundle parent;
    for (int test = 0; test != 5; ++test) {
        ParticleSystemBase particle;
        particle.m_instance = test == 0 ? nullptr : &first;
        particle.m_parent = test >= 2 ? &parent : nullptr;
        parent.objectTemplate.id = test == 2 ? 7 : CID_EffectBundleTemplate;
        parent.m_instances = {&first, &second, &first};
        parent.m_viewMasks = {11, 22, 33};
        classes.manager = test == 4 ? nullptr : &manager;
        classes.parent = &parent;
        classes.expected = test >= 3 ? 2 : 3;
        order.clear();
        particle.destroy(test % 2 != 0);
        assert(particle.destroyed && particle.forceSeen == (test % 2 != 0));
        assert(particle.m_instance == (test == 0 ? nullptr : &first));
        assert(order == (test == 0 ? std::vector<int>{4} :
                         test == 4 ? std::vector<int>{2,4} : std::vector<int>{2,3,4}));
        if (test >= 3) {
            assert(parent.m_instances == (std::vector<geom::IParticleSystemInstance*>{&second,&first}));
            assert(parent.m_viewMasks == (std::vector<unsigned char>{22,33}));
        }
    }
    parent.removeParticleSystemInstance(nullptr);
    assert(parent.m_instances.size() == 2 && parent.m_viewMasks.size() == 2);
}
'''
    with tempfile.TemporaryDirectory(prefix='particle-destroy-', dir=args.build) as temp:
        path = Path(temp)
        cpp, exe = path / 'check.cpp', path / 'check'
        cpp.write_text(prelude + remove + destroy + checks)
        for dedicated in (0, 1):
            subprocess.run(['clang++', '-std=c++14', '-O2', '-DDEDICATED=' + str(dedicated),
                            '-include', str(root / 'Code/BF2/Core/BuildConfig.h'),
                            str(cpp), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
    print('PASS: particle parent/mask removal before manager lookup and Object teardown')


if __name__ == '__main__':
    main()
