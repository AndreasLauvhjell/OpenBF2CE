#!/usr/bin/env python3
"""Puts the proof marker into every override file (obf2_*.fx). Run it again after any gen-*.py. Safe to repeat: a file that has the right marker is left alone.

The marker is one unused effect parameter behind the tier include:
    #if OBF2_TIER > 2005
    int OBF2_Active_bf2_RaShaderSTM = OBF2_TIER;
    #endif
The renderer looks the name up in every compiled effect (Code/BF2/Geom/EnhancedShaderRedirect.cpp, enhancedNoteEffect). So the log can say which overrides are really
in use and for which tier, and "SUMMARY: x of y overrides active" is a proof, not a guess. At 2005 (and on D3D9) the marker is not there: the text stays stock.
pack-enhanced-shaders.ps1 stops when a file has no marker or a wrong name."""
import glob, os, re
here = os.path.dirname(os.path.abspath(__file__))
for path in sorted(glob.glob(os.path.join(here, 'obf2_*.fx'))):
    name = 'OBF2_Active_' + os.path.basename(path)[len('obf2_'):-len('.fx')]
    text = open(path, encoding='latin-1', newline='').read()
    if re.search(r'^int ' + re.escape(name) + r' = OBF2_TIER;', text, re.M):
        print('has it ', os.path.basename(path)); continue
    assert 'OBF2_Active_' not in text, path + ': marker with another name'
    include = re.search(r'^#include "shaders/OpenBF2_Tier\.fxh"[^\r\n]*(\r?\n)', text, re.M)
    assert include, path + ': no tier include'
    nl = include.group(1)
    marker = nl.join(['#if OBF2_TIER > 2005', 'int ' + name + ' = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)', '#endif', ''])
    text = text[:include.end()] + marker + text[include.end():]
    open(path, 'w', encoding='latin-1', newline='').write(text)
    print('added  ', os.path.basename(path))
