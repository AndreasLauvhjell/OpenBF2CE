#!/usr/bin/env python3
"""Generate function ledgers for the small retail 1.50 Win32 images.

One row per supplied Ghidra function, including thunks, plus extra-functions.csv.
Uses rend_ledger's source parser, marker propagation, function-list reader and commit
history convention, and pe_evidence's read-only PE reader. Python standard library only.

Image attribution: explicit image names override path ownership. Generic PE and bare
addresses belong to Memory.dll only under Code/BF2/Memory, BF2Audio.dll only under
Sound/SoundEngine, and TextureAtlasBuilder.dll only under its builder subtree. The
VoIP shell belongs to BF2VoipServer.exe; the remaining VoIP paths default to the DLL.
Sound outside SoundEngine, shared BfMemory adapters, and other Code paths require an
explicit image name. ELF, fh2, E9/editor, RendDX9, SwiffPlayer and dedicated-image
tags suppress attribution until another image tag. An address must be a listed entry;
data/label prefixes (including ds:), offsets and range ends never claim functions.
The first such address in an attached definition/declaration comment claims the body;
the others are citations only. A declaration resolves only to a unique same-image
definition with the same qualified name, parameter count and constness. Unambiguous
PE export names can also match unique source definitions; this is recorded per row.
An optional ties.csv supplies binary-evidenced identities after citations and exports;
its qualified symbols resolve to exactly one definition in the named file. Overloads
require parameter types. Duplicate entries and invalid evidence are rejected; ambiguous
definitions and definitions claimed by multiple table entries stay open.
No neighbour, filename, RTTI slot guess or incidental body operand establishes done.

Status precedence: skip (thunk), library (identified runtime/library name or explicit
mechanically checked evidence), generated (checked compiler emission), stop, chosen, done, todo. Stop/chosen/done follow
rend_ledger. Ambiguous body claims stay todo. This measures attribution, not fidelity.

Coverage uses exact ranges.tsv from ExportPeCoverage.java, never [entry,entry+size):
Ghidra sizes count noncontiguous bodies. All uncovered bytes remain unexplained unless
an entire gap between covered bodies consists of int3/nop bytes. Raw file alignment
outside the section's virtual size is excluded. Supplement ranges are checked in as
addresses/sizes; every original function's range sum must equal its supplied size.

--discover writes candidate entries under out/: direct calls from covered instructions,
PE exports, SafeSEH/EH3 unwind entries, absolute import jumps, CRT initialization and
atexit callbacks, stored callable tables containing at least two known function
entries (no interior-body pointers), and byte-identical named CRT bodies. These
candidates are added only in a private Ghidra project with AddPeFunctions.java;
--supplement-from records the resulting added functions and ranges, refusing changes
to any supplied function size. The evidence for every added entry is retained.
Relocation targets alone are never treated as function entries.
"""

import argparse
import collections
import csv
import hashlib
import json
import os
from pathlib import Path
import random
import re
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rend_ledger as rl
import marker_check as mc
from image_citations import ATLAS, TAG_RE, default_image, image_tag
from pe_evidence import PE

REPO = rl.REPO
EXPORT = "out/pe-ledger/exports"
GAME = os.environ.get("BF2_RETAIL_GAME_DIR")  # folder holding the original 1.50 Win32 images
IMAGES = {
    "audio": (("BF2Audio.dll", "BF2Audiodll"),),
    "voip": (("BF2VoipServer.dll", "BF2VoipServerdll"),
             ("BF2VoipServer.exe", "BF2VoipServerexe")),
    "atlas": (("TextureAtlasBuilder.dll", "TextureAtlasBuilderdll"),),
    "memory": (("Memory.dll", "Memorydll"),),
    "launcher": (("BF2ServerLauncher.exe", "BF2ServerLauncherexe"),),
}
PATHS = {
    "audio": ("Code/BF2/Sound", "Code/BF2AudioAbi", "Code/RendDX9Abi/BfMemory.cpp"),
    "voip": ("Code/BF2/VoipServer", "Code/VoipServerAbi",
             "Code/BF2/Game/GameServer/VoipServerConnection.cpp",
             "Code/BF2/Game/GameServer/VoipServerConnection.h",
             "Code/BF2/Game/GameServer/VoipServerInternal.cpp",
             "Code/BF2/Game/GameServer/VoipServerInternal.h"),
    "atlas": (ATLAS,),
    "memory": ("Code/BF2/Memory", "Code/RendDX9Abi/BfMemory.cpp", "Code/RendDX9Abi/BfMemory.h"),
    "launcher": (),
}
STATUSES = ("skip", "library", "generated", "stop", "chosen", "done", "todo")
COLS = ("image", "address", "size", "symbol", "file", "status", "commit",
        "file_inferred", "library", "cited", "evidence")
TIE_COLS = ("image", "address", "symbol", "file", "evidence", "detail")
TIE_EVIDENCE = {"export", "vtable", "imports", "string", "calls", "constants"}
SAMPLE_SEED = 0xBF2A150
ALL_IMAGES = {image.lower(): image for images in IMAGES.values() for image, _ in images}
CRT_NAMES = (rl.CRT_NAMES - {"entry"}) | {
    "__CRT_INIT@12", "__RTC_Initialize", "__ArrayUnwind", "__allshr", "__alldiv",
    "__allmul", "__aulldiv", "__allshl", "__setdefaultprecision", "report_failure",
    "`eh_vector_constructor_iterator'",
}

# Counts from independent instruction comparisons. Hashes bind the observations
# to the complete tie table and all compiler/library memberships (not git IDs).
# Raw selections and instructions remain private; stale counts are never shown.
COMPARISONS = {
    "audio": ("11d16b5d993925ecfb4f7e2eb9a730dd2b40757ec58070f61a23d0c64833c42b", {"BF2Audio.dll": (8, 5, 0)}),
    "voip": ("eafeb33f1513f74585f48a1354ff7cdd010405eec605cf31d45766431bd0875c", {
        "BF2VoipServer.dll": (8, 5, 0), "BF2VoipServer.exe": (0, 5, 0)}),
    "atlas": ("3441540f0441487fb91932264cd094d3cfd78e1add123d225753ccb97c912df4", {"TextureAtlasBuilder.dll": (8, 5, 1)}),
    "memory": ("b71205de35e922fc54ec51282067000fc3d96cf9900fc4f7598bd628b4a14d41", {"Memory.dll": (6, 5, 0)}),
    "launcher": ("8601981b2642515d08df46317dafb41fa02a5f6da94534a1815ac22e77f686bb", {"BF2ServerLauncher.exe": (0, 5, 0)}),
}


# Individually inspected 1.50 bodies, not address-range guesses. Each entry is
# (exact Ghidra size, ledger status, family, evidence). The complete image hash
# binds instructions, imports, exception records and callers to this review.
# STL records include their source-defined catch/continuation fragments;
# generated records are implicit special members, deleting wrappers or EH glue.
# These are attribution decisions, not assertions of native STL byte parity.
REVIEWED_BODIES = {
    "BF2VoipServer.dll": (
        "06b66699959d3ed2dad9aef8637857075c5b4a13dcbed0783ff322fedf3f10de", {
            0x1001C7A0: (138, "library", "stl", "map sentinel allocation 2C; Allocate 2C; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 b6caa6dfad29c72fb3d0546b86be1b34309f8badef73403634b47328df021203."),
            0x1001C82A: (21, "generated", "cleanup", "map allocation catch; Parent 1001C7A0; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 329c36ea7bf2e2f24df35a2a6d5b64ac501633e9e54da01ee36aa0fcc148f120."),
            0x1001C840: (138, "library", "stl", "map sentinel allocation 30; Allocate 30; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 8a0f05ad83698d448b5d48a403f1db571de8b9e42031b7c47443bb3dd8ed1d1c."),
            0x1001C8CA: (21, "generated", "cleanup", "map allocation catch; Parent 1001C840; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 79b4b0d0692b27b2fafd38327d3e0eeff9e1b12619999007e91d5a44f5d4b569."),
            0x1001C8E0: (138, "library", "stl", "map sentinel allocation 48; Allocate 48; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 86755983db9490d9df06ef321315566c9e328b0676c74d32dbf51ef084bfe6c2."),
            0x1001C96A: (21, "generated", "cleanup", "map allocation catch; Parent 1001C8E0; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 7bc8cbd1fa0c054a7ee45e6c0d218607749c57a7679350e07e3182693d0d029d."),
            0x1001C980: (138, "library", "stl", "map sentinel allocation 38; Allocate 38; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 1af0b9946ca4d4dab30bb79e846d43a4ca913e788718f05a75e756273d22fb3b."),
            0x1001CA0A: (21, "generated", "cleanup", "map allocation catch; Parent 1001C980; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 911256b20953e1937aa4f8566223c0d305bc3b4195865738881a63f81f574be6."),
            0x1001CA20: (138, "library", "stl", "map sentinel allocation 20; Allocate 20; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 81570bcacc1f193279e223e23257dee4ba79a3fedd217072b4304eb5e6e22bdf."),
            0x1001CAAA: (21, "generated", "cleanup", "map allocation catch; Parent 1001CA20; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 2f9da31cdf3ac09cc0cae5943ef4ca0afd6e4151faabb02e33bd1f14ff46ba02."),
            0x1001F110: (138, "library", "stl", "map sentinel allocation 30; Allocate 30; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 f73820da89dc3e306be70e40e5a91987c1ccdeed4ce567044ae1e586d0683ff8."),
            0x1001F19A: (21, "generated", "cleanup", "map allocation catch; Parent 1001F110; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 3bda85489137cb8c977ee88258a786fda77803cd6e64f07542e698bda71668e5."),
            0x1001F1B0: (138, "library", "stl", "map sentinel allocation 24; Allocate 24; three nullable link stores zero, color at size-4=1 and nil at size-3=0; SEH allocation cleanup/rethrow. No engine data initialized. Listing SHA256 7f8f4fac305e67baf2e5d2e4831cf19daae7858d1704d29194fba1fb04d8d81a."),
            0x1001F23A: (21, "generated", "cleanup", "map allocation catch; Parent 1001F1B0; saved allocation EBP-18 freed through 1000A070 then _CxxThrowException(0,0). Listing SHA256 b85232e54600421010e5001b562f1643c07f1f12210077a0ab5898f60a2f3445."),
            0x1001F250: (113, "library", "stl", "NoCase map find; lower_bound1000CE90; compare input against node key using _stricmp; accept candidate >=0, else end; iterator output. Listing SHA256 3b569d986b2f4584c1995aaa3abb8763c3571287b891089751a24172b156bf4a."),
            0x1001F5BC: (117, "library", "crt", "_ftol2; _ftol2: complete FISTP64 plus residual/sign correction, saved x87 sign and low/high word zero case; same original conversion as EXE421164. Listing SHA256 3de2f60648a9a7f3b7fbf96ccbba0fd8d28bf1ddcee184f6817710a8e28c9dd5."),
            0x1001F6A8: (31, "library", "crt", "_EH_prolog; _EH_prolog: push -1/handler, install FS:[0], save frame and return into body. Listing SHA256 76605b1d542e41d61e04ffadef6a2e603f4b7526680b08a374f087a2264d9405."),
            0x1001F963: (24, "generated", "cleanup", "CRT constructor iterator unwind; Saved flag EBP-1C, if0 forward saved array/count/size/destructor to __ArrayUnwind1001F8BD then RET. Listing SHA256 49f3eaf9e7fea2e87eecb747a195787012a47d45f98111ec1fa225b96bc9766a."),
            0x1001F9CC: (61, "library", "crt", "CRT terminator walker; CRT terminator walker: SEH prolog1001FA38, empty table10027CA8..10027CA8, nonnull callback loop, SEH epilog1001FA73. Listing SHA256 82f6d4937d75dbf00e7caf13036a4750f8d70a723118e1786f38c2b73f181717."),
            0x1001FA16: (32, "library", "crt", "CRT default _DllMain@12; CRT default _DllMain@12: attach reason1 and zero managed flag100314EC -> DisableThreadLibraryCalls(module); return1. This is the compiler default DLL entry, no engine initialization. Listing SHA256 f7c373b52167b8deae8d71fd0259ab9cbfb1b041b3bbfc65dbc5d0ac3411535f."),
            0x10020B10: (10, "generated", "atexit-destructor", "Win32 system info static exit callback; Constant receiver1002C6C8, tail JMP100097E0; atexit registration100096FE. Missing concrete class remains separate. Listing SHA256 d6d47a711f5dfbff5ff649121973f8a97fab5444c65266c59785b7cf6e71c205."),
            0x100151B0: (34, "generated", "scalar-deleting-destructor", "Console scalar deleting destructor; Restore base table10026260; flags bit0 delete1000A070; receiver result RET4. Listing SHA256 39ea7d5943bb0b2f770b9bab1603fe3699cb3dfda5da32e291bb3d2acb5213c3."),
            0x100153C0: (37, "library", "stl", "list<string> node constructor; list<string> node constructor: next/prev then copy string+8; receiver RET12. Listing SHA256 6184585afcadab997efac5b4870c6946bdb3a65630fa6e0bf44136871d0f37d8."),
            0x100153F0: (25, "library", "stl", "map maximum nil45; map maximum nil45: follow right8 until child nil45, return previous. Listing SHA256 c14944d1350a6b07bea8dc0d91529154afd3d9ab7218c22a2e94e3ff8307d327."),
            0x10015470: (25, "library", "stl", "map maximum nil2D; map maximum nil2D: follow right8 until child nil2D, return previous. Listing SHA256 dd158f331e3390a6622577b290282f957a3527b929b55c0de3339bf27a1b9a4d."),
            0x10015490: (87, "library", "stl", "map right rotation; Move left pivot up, reparent right subtree when nonnil; root/parent link repair, pivot.right=old and old.parent=pivot. nil2D for10015490, nil45 for10015710; previously reviewed exact per-body table retained. Listing SHA256 5bad3b4804d66fab8e9b099af9fd695b0d6546a193b9824f67cae391ee6e84df."),
            0x100155B0: (111, "library", "stl", "DllStlAllocator list<pointer> sentinel; DllStlAllocator list<pointer> sentinel: allocate12, null-aware self links0/4; catch1001561F. Listing SHA256 6896fd463c5e0354f9e597a2c13951e36539c604a96ab7dcf1c6a473e74be49d."),
            0x1001561F: (17, "generated", "cleanup", "container allocation catch; Parent100155B0; free saved allocation EBP-14 then _CxxThrowException(0,0). Listing SHA256 3cb24d7d875c277bdb60698d208dfcf46089d488db34ad5aa50baf2bae4911e6."),
            0x10015640: (103, "library", "stl", "NoCase map lower_bound nil45; NoCase map lower_bound nil45: _stricmp(node.key,input)<0 goes right else save and left; result head when absent. Listing SHA256 d7e57f5c8c67844daa131949d26fdb94f527d21a8b63a15f31b636754c7951b6."),
            0x10015710: (87, "library", "stl", "map right rotation; Move left pivot up, reparent right subtree when nonnil; root/parent link repair, pivot.right=old and old.parent=pivot. nil2D for10015490, nil45 for10015710; previously reviewed exact per-body table retained. Listing SHA256 9e9239c98ab337a5561efc10e8e538c1f2441def367eaa7d976b922339caf3e5."),
            0x100157C0: (105, "library", "stl", "DllStlAllocator list<pointer> node allocation12; DllStlAllocator list<pointer> node allocation12: previous/next/pointer copied, catch10015829 frees/rethrows. Listing SHA256 217604806d559663bd12e26d486d0bbb30a53b29000f3f7215c6468e23dcd2cb."),
            0x10015829: (17, "generated", "cleanup", "container allocation catch; Parent100157C0; free saved allocation EBP-14 then _CxxThrowException(0,0). Listing SHA256 7e2779062341f00daf04ee30ab25660479e2ac8575da0c13ded7a9a73f835bea."),
            0x100158F0: (72, "library", "stl", "map<string,string> node constructor; map<string,string> node constructor: links0/4/8, deep key+C/value28; color44 input, nil45 zero; receiver RET20. Listing SHA256 48f7763826c07caa8ed2856a757e8826f46882c66ca943d426194f047f246d9b."),
            0x10015B30: (38, "library", "stl", "deque<string> subscript; deque<string> subscript: offset+index, unsigned wrap once by map size; return allocated element pointer; no bounds check. Listing SHA256 aece35feebb28231c6645cb3a962f41a342c1ed6aeb467ab9e4ad284a6e42a5e."),
            0x10015B60: (111, "library", "stl", "list<string> sentinel; list<string> sentinel: allocate24, null-aware self links0/4; catch10015BCF. Listing SHA256 d66649789814a5a7d8a16c4d9c266b5a69a5cd31d2ba741f08d404a438fcb379."),
            0x10015BCF: (21, "generated", "cleanup", "container allocation catch; Parent10015B60; free saved allocation EBP-14 then _CxxThrowException(0,0). Listing SHA256 4fd5ce624539caacf2724570c7af6712b86e0d625410a00f70d14ee51de4dea2."),
            0x10015BF0: (109, "library", "stl", "list<string> node allocate24, nullable153C0 link/string construction; catch10015C5D.; list<string> node allocate24, nullable153C0 link/string construction; catch10015C5D. Listing SHA256 b44fdafd26ec8875ae83cf1eb8ee38c80a62f5841d7dac1c1ba9b99edff9ae09."),
            0x10015C5D: (21, "generated", "cleanup", "container allocation catch; Parent10015BF0; free saved allocation EBP-14 then _CxxThrowException(0,0). Listing SHA256 c155c991a46ab64abf44968962f785b60e369287edfd630afea3d0e646c306dc."),
            0x10015C80: (100, "library", "stl", "list<string> checked size increment; list<string> checked size increment: 09249249-size <count throws list<T> too long, else add. Listing SHA256 9a284bc1b7ad53e476bd6ae934f418e92207716c3261dbef4c4dd33e20247604."),
            0x10015CF0: (117, "library", "stl", "map<string,string> node allocate48, nullable158F0 deep copy with links/color; catch10015D65.; map<string,string> node allocate48, nullable158F0 deep copy with links/color; catch10015D65. Listing SHA256 02224b9979fc799f3037b706b2d36735c02518d8c53207ee3a27a35afbf7946b."),
            0x10015D65: (21, "generated", "cleanup", "container allocation catch; Parent10015CF0; free saved allocation EBP-14 then _CxxThrowException(0,0). Listing SHA256 cc231783c46d910226035b1db919acd1aa98fb413aedbc79639c3ddd1d1c1ec7."),
            0x10015D80: (100, "library", "stl", "list<pointer> checked size increment; list<pointer> checked size increment: 3FFFFFFF-size<count throws list<T> too long, else add. Listing SHA256 012c5071c76325c03149533553772903511c009c0eb20f4774ab34411bfbdb78."),
            0x10015DF0: (138, "library", "stl", "map sentinel allocate48; map sentinel allocate48: nullable link construction, color44=1, nil45=0; catch10015E7A. Listing SHA256 1c141cfd161318bd2216fa98633cecf67f60d9aba02ad557f8a442f5cea9a8b6."),
            0x10015E7A: (21, "generated", "cleanup", "container allocation catch; Parent10015DF0; free saved allocation EBP-18 then _CxxThrowException(0,0). Listing SHA256 6245a8bd2561df42d05a806ecbf09b8ed9de9a6a03f49290a42654687225ce70."),
            0x10015E90: (138, "library", "stl", "map sentinel allocate30; map sentinel allocate30: nullable links, color2C=1,nil2D=0; catch10015F1A. Listing SHA256 1951f264240cb5852958cee7a0fe01aad364670ad8b44e924da911f8edaccca3."),
            0x10015F1A: (21, "generated", "cleanup", "container allocation catch; Parent10015E90; free saved allocation EBP-18 then _CxxThrowException(0,0). Listing SHA256 0cce1a4d0f8de529f3f28648abb0577adb7f50393c6249b9298f45ca6130cffd."),
            0x10015FF0: (113, "library", "stl", "NoCase map find; NoCase map find: lower_bound15640, head test, _stricmp(input,node.key)>=0 accepts candidate; else head; hidden iterator. Listing SHA256 5504c56525246d71ac320c94a4a4f2be276795dfb07850a6c9edd7dd8bd05280."),
            0x10016070: (53, "library", "stl", "list<string> insert before position; list<string> insert before position: create15BF0, checked size+1, position.prev and oldprev.next repaired. Listing SHA256 9c7a0b14a127c358dd60c5feddc0cd2cf27a2d08bdd171de47d49d52340a366e."),
            0x100160B0: (380, "library", "stl", "map insert/rebalance; map insert/rebalance: unsigned size>04924922 throws; allocate string/string48; attach root/left/right with extrema; mirrored red/black parent/uncle recolor and rotations; root black; hidden iterator. Listing SHA256 058a2d398117f1e8dd7156ddc69268467f3e059d87c348cf26dc05a334eed8f5."),
            0x10016230: (668, "library", "stl", "map<string,string> erase; map<string,string> erase: nil45 invalid iterator throws; successor increment; splice0/1/2 children; root/extrema repair; mirrored sibling/near/far black-height cases, two string destructors value then key; free; nonzero size--; successor result. Listing SHA256 73e13d76561849900b631d7c9e9c87f8974935597e6538e806aed68b887c00f0."),
            0x100164D0: (67, "library", "stl", "list<string> erase; list<string> erase: end is no-op; otherwise save successor, unlink both neighbours, string destructor/free, size--; hidden successor result. Listing SHA256 a39c50e2b24e7f65d3b67c7118f5adfe333f5001daa34c6bdb91d3d670f6ceae."),
            0x10017420: (53, "library", "stl", "list<string> push_back; list<string> push_back: sentinel position, allocate15BF0, size check15C80, relink tail. Listing SHA256 0c4f5d962677880e731a871c4313c0a1fa5e7af3e3dce29f0e0409089b9d4f2d."),
            0x10017460: (63, "library", "stl", "list<string> clear; list<string> clear: self-link sentinel, size0, walk saved old chain, destroy strings and free nodes. Listing SHA256 c887a49e28f2941de1cefe29c1f3d104560ede937f158edb8ff2e40eb4ae58cd."),
            0x100174A0: (276, "library", "stl", "NoCase map unique insert; NoCase map unique insert: _stricmp descent, predecessor/begin duplicate check, duplicate iterator,false; else160B0 insert iterator,true. Listing SHA256 3a142795a320ce685c96714cc33e843eae196bb15d805939a079b8a1e6a8ab63."),
            0x100175C0: (53, "library", "stl", "DllStlAllocator list<pointer> push_back; DllStlAllocator list<pointer> push_back: allocate157C0, checked increment15D80, relink sentinel/tail. Listing SHA256 a3da8e149ea53b64b1bd4bb014b0e99bac29a9a52442fbf9b9d7b051806bb7aa."),
            0x10017600: (81, "library", "stl", "map<string,string> recursive erase; map<string,string> recursive erase: nil45 stop; recurse right, save left, value then key destructors/free, tail-walk left. Listing SHA256 11989674abca21fdf77cf55fa6496337bd09619ea69e4f1b105f3e9df8c94cdd."),
            0x10017660: (104, "library", "stl", "list<string> insert range; list<string> insert range: walk source nodes first!=last,16070 insert each before same destination; catch176C8 removes constructed range and rethrows. Listing SHA256 9a017bff739791ebdcd1c6f5cba2f9b3d94ba154f7a7d09f9e4e849a59d902b5."),
            0x100176C8: (46, "generated", "cleanup", "list range insertion catch; Parent10017660; unlink/destroy successfully inserted string nodes with164D0, then _CxxThrowException(0,0). Listing SHA256 924a886bfc371258814f6bc6899bd3a5b6de2f126e1076093f1b6b46e74509e4."),
            0x10017BD0: (176, "library", "stl", "map erase range; map erase range: whole range recursively destroys root and self-links sentinel/root/extrema,size0; partial increments successor before16230 erase; hidden final iterator. Listing SHA256 6891dc8cc5276bd0f2895a180ae9740bf77e054f188376aeae78742c7368a73f."),
            0x10017C90: (657, "library", "stl", "map<string,word> erase; map<string,word> erase: nil2D invalid iterator throw, successor/splice/root/extrema repair, mirrored red-black fixup via15410/15490; key destructor and free, nonzero size--; successor result. Listing SHA256 8e778b561a4c4f96b61998572c5c0e4699698c3ca1cee9cd273ee419d88b53a3."),
            0x1001AE30: (176, "library", "stl", "map<string,word> erase range; Whole begin/end destroys tree17F30, repairs head/root/extrema and size0; partial increments successor then17C90 erase, hidden final iterator. nil2D. Listing SHA256 b68d74be85040493854d79f9b5cdb5f1ebd71792ca458d22e1e665fc31098a97."),
            0x1001AEF0: (145, "generated", "implicit-destructor", "OldConsole::Level implicit destructor; Three strings reverse64/48/2C, list clear/free sentinel, constants map clear/free then variables map; no user side effects. Listing SHA256 2d12bc5fe47b0527a70753a1d92131c6a5dc4edabdc7315727b73c53de27459a."),
            0x1001C770: (33, "generated", "scalar-deleting-destructor", "OldConsole scalar deleting destructor; CALL1001C310 destructor; flags bit0 delete1000A070; receiver result RET4. Existing exact per-body membership retained. Listing SHA256 06422ec18a8e995d7a7e4b33ff4af2fd55b6e363d1a08b96b20b554281d792fb."),
            0x1000DA98: (23, "generated", "implicit-destructor", "folded implicit destructor of string-result console bindings; Destroy string member+A4, restore base vptr100239E8; no user effect beyond member/base destruction. Shared by workingPath/run/listVariables and reflection classes. Listing SHA256 1dd8d3b03c2a4f846cdee70a4085b78b17e12d91da4e13682592bd8ba698618c."),
            0x1000DE97: (81, "library", "stl", "DllStlAllocator list<pointer> node creation; Allocate12; copy previous/next/payload pointer; null allocation arm retained; EH catch1000DEE8 frees allocation. Listing SHA256 b86038e757710ec98417d005a095abbde7075381e55006dbff30af14a10ebec6."),
            0x1000DEE8: (18, "generated", "cleanup", "list node construction catch; Free EBP-14 allocation through1000A070 then _CxxThrowException(0,0); associated parent1000DE97. Listing SHA256 e084b526e5f06cea21aeb947c2d00a9d94ff912221c91b1ab19dd2d45c8f34c8."),
            0x1000DEFB: (74, "library", "stl", "list size growth check; Unsigned 0x3FFFFFFF-size<count throws length_error with list<T> too long; else add count. Listing SHA256 1832e13a5887a9f97d25ce26b569ca14cf2a15d1e8ccc171b042ad36ad1bbe44."),
            0x1000DF45: (49, "library", "stl", "list pointer insertion; Create node from position.prev/position/value; increment count1 with size check; relink both neighbours; RET8. Listing SHA256 df1178e5d2297888ae852444c87363672362936542c79e2b332159b66aab3cd5."),
            0x10010322: (31, "generated", "scalar-deleting-destructor", "string-result console binding scalar deleting destructor; CALL1000DA98; flags bit0 selects operator delete1000A070; return receiver RET4. Listing SHA256 018b892e71bd137109021e778c3a31778bed67e6cca50f9dc5156fa9811821d3."),
            0x10010F2F: (68, "library", "stl", "set<string>::find; Call lower_bound10010F73; nil+29; imported string less(input,candidate.key) rejects non-equal candidate; hidden iterator result. Listing SHA256 5a22c6d7cf53abefd883a573d17452ee382a8904ccb8b9f5162e62850afcfb0d."),
            0x10010F73: (57, "library", "stl", "set<string>::lower_bound; Root/head+4, nil+29; imported string less(node.key,input) goes right else save candidate/left; return head if absent. Listing SHA256 ce790e2ac40b48f2bc499e209419a6327fc1dc82ea61838bb8e1bcc2834b39b9."),
            0x100126A3: (32, "generated", "scalar-deleting-destructor", "scalar-result console binding scalar deleting destructor; Restore base vptr100239E8; flags bit0 selects operator delete1000A070; return receiver RET4. Listing SHA256 2b1722e7389e1ab3a46d02cbd9193376c097ae5fb43f493f6a73828a24dfcd61."),
            0x100132D7: (76, "library", "stl", "pair<string,string> default construction; Default temporary second then first, copy both into hidden pair result, destroy temporaries; RET4. Listing SHA256 b51c9190e2bc96e885ff43cd61fa2e2552a327273cfe3e6700132afe3aaf12c3."),
            0x10015380: (27, "library", "stl", "map subtree minimum; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00404E70, 10 instructions; template SHA2564654e7d848b215e53ea167550513cd8a1e41652ba1a49771882794aac3afe8af; substitutions 0x10015390=0x00404e80;0x1001539a=0x00404e8a. Transferred decision: Follow left+0 until child nil+45; return previous node. Listing SHA256 a468140dc2730b186fd828783549506f1bff204a448a9e7d9814958a551e93d4. Listing SHA256 b1d3c2c8c0fc344ac0e246595d9e25a28151d3096402cc8958ae4d4d263cded2."),
            0x100153A0: (27, "library", "stl", "map subtree minimum; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00404DF0, 10 instructions; template SHA256669367b4aa36cfbd22f10139de35ee42f3064eb860f7bd70b2246858b58e69c3; substitutions 0x100153b0=0x00404e00;0x100153ba=0x00404e0a. Transferred decision: Follow left+0 until child nil+2D; return previous node. Listing SHA256 fe0023ddb03627b448711560c34a3032e68d47cf719c1644aa0e89e00136b32c. Listing SHA256 17ff26d4ddd4e11817b4a647400c8db7bf29e9f9159f2df85365ecb4a44066c7."),
            0x10015410: (83, "library", "stl", "map left rotation nil+2D; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00404D90, 35 instructions; template SHA25673aa898db72b563b2e6c792de5fec60f2083049c0d681c0427e3a948b6f8eb01; substitutions 0x1001542a=0x00404daa;0x10015445=0x00404dc5;0x10015457=0x00404dd7. Transferred decision: Move pivot.right up, reparent left subtree when nonnil; repair root/head or parent link; pivot.left=old and old.parent=pivot; nil+2D. Listing SHA256 f1ec24d9c493d98e5bde4eb584669d445b3785ac8a007d5b8982a5d5278d2b0c. Listing SHA256 c31888d19e05e81ae8f2e601598044a9490a772ddc9e0f9f07aaa93bcafdfcb3."),
            0x100156B0: (83, "library", "stl", "map left rotation nil+45; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00404E10, 35 instructions; template SHA2567e6c6bfb7cfbb09f4e7bd7249019edf3bda1b1ad5f0d1f93aeb3d440bf7e57a6; substitutions 0x100156ca=0x00404e2a;0x100156e5=0x00404e45;0x100156f7=0x00404e57. Transferred decision: Move pivot.right up, reparent left subtree when nonnil; repair root/head or parent link; pivot.left=old and old.parent=pivot; nil+45. Listing SHA256 865bc9c57d7a95bd82ef570ebca67642ec36824ffd1221accc10391d2c197ef9. Listing SHA256 141d2ac371c3401f28a72af8a4f66604139363dc68af26379f95362daeade14a."),
            0x10015770: (75, "library", "stl", "map iterator increment nil+45; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00405080, 28 instructions; template SHA2561602de055e4bfbc9416f68c14a9cd7ec4d48dbb149d557d6228924f316b57749; substitutions 0x10015790=0x004050a0;0x1001579a=0x004050aa;0x1001579d=0x004050ad;0x100157a6=0x004050b6;0x100157b8=0x004050c8;0x100157ba=0x004050ca. Transferred decision: Nil receiver no-op; nonnil right -> minimum; else ascend while right child to first parent; write iterator; nil+45. Listing SHA256 bc4c91342f3424222f5720708c10c05e3c034e492abccb116632975956352cac. Listing SHA256 012c09d87b1d6309eb4f14730e7b7cf4f501db2628f2449d06ebe7906871eebd."),
            0x10015840: (75, "library", "stl", "map iterator increment nil+2D; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00405030, 28 instructions; template SHA256053674d53ea565c93caed355fec5ddf27c22ba75e763a2c52a5cfa9082e6bd39; substitutions 0x10015860=0x00405050;0x1001586a=0x0040505a;0x1001586d=0x0040505d;0x10015876=0x00405066;0x10015888=0x00405078;0x1001588a=0x0040507a. Transferred decision: Nil receiver no-op; nonnil right -> minimum; else ascend while right child to first parent; write iterator; nil+2D. Listing SHA256 69614d1f20b08d91d619aded44a8f453297ae2a5a5030c9a774da466d394a8f3. Listing SHA256 cba3f3b36ab72d3fcbb54f2b99e6d09d1961579964ed61ad8daabf8c4ec7c6e8."),
            0x10015890: (81, "library", "stl", "map iterator decrement; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00407210, 33 instructions; template SHA256a17c4ebc2f4be2055a4718da20a8c57a1b49cd66de147fec3674c106845f409e; substitutions 0x1001589e=0x0040721e;0x100158b0=0x00407230;0x100158bb=0x0040723b;0x100158be=0x0040723e;0x100158c7=0x00407247;0x100158d8=0x00407258;0x100158e0=0x00407260. Transferred decision: Head/nil ->rightmost; nonnil left ->max; else ascend while left child, preserving nil behavior; nil+45. Listing SHA256 e963684c442b2d0351c33c316b91e19189141840d69921b76c7b03219e0a71e9. Listing SHA256 c6c1fa1f53e7efabb86d090accff0ffb9ba08845ac504a41639f446f78236cf9."),
            0x10017F30: (65, "library", "stl", "map recursive erase; Exact whole-instruction/call-graph pair BF2VoipServer.exe:0x00405FC0, 28 instructions; template SHA25627fd25f56fb1341bc5939d6e92d21dc3798ece6e8b88880e4f2a326fa9b072c0; substitutions 0x1000a070=0x0040f6e0;0x10017f30=0x00405fc0;0x10017f43=0x00405fd3;0x10017f6a=0x00405ffa;0x10022068=0x004230ec. Transferred decision: Nil+2D stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 d4eca1459385b558a615b76e5fed28cd4834d05daf635f4e183aef2cb90f32ec. Listing SHA256 1d093ba835593a118189b1916fe5b261796d61c32da8a03fe55356ec84465d17."),
            0x10009C10: (64, "generated", "scalar-deleting-destructor", "system-information deleting destructor; Restore vptr; conditional FreeLibrary, string and base teardown; TEST flag bit1 at 0x10009C3A, conditional delete receiver, return receiver, RET4. Inlined destructor 0x100097E0. Windows class spelling and callable member type declarations unavailable; recovery blocked, not a self-contained known-signature body."),
            0x1000A260: (40, "generated", "scalar-deleting-destructor", "SocketManager deleting destructor; Vptr restore then WSACleanup at 0x1000A26C, TEST delete flag bit0, conditional bf_free, returns receiver RET4. Destructor cleanup differs from empty current destructor; no independent destructor entry to cite."),
            0x1000A370: (34, "generated", "scalar-deleting-destructor", "ISocket deleting destructor; Restore base vptr 0x100236B4; TEST flag bit0, conditional bf_free; return this RET4."),
            0x1000A830: (56, "library", "stl", "list<Address> node constructor; Two link pointers then 16-byte sockaddr and length byte copy to +8 payload; RET12. Called solely by list node allocation 0x1000AAE0, not engine Packet constructor."),
            0x1000A9D0: (62, "generated", "scalar-deleting-destructor", "UDPSocket deleting destructor; Vptr, handle -1 guard, closesocket/reset -1; base vptr; TEST bit0, conditional delete; return this RET4. No separate destructor entry."),
            0x1000AAE0: (109, "library", "stl", "list<Address> node allocation; Allocate0x1C, nullable placement constructor 0x1000A830, SEH allocation cleanup, return node RET12."),
            0x1000AB4D: (21, "generated", "cleanup", "list<Address> allocation catch; Free saved allocation at EBP-14 then _CxxThrowException(0,0) rethrow; parent 0x1000AAE0 handler 0x100201B0."),
            0x1000AB70: (100, "library", "stl", "list<Address> checked size increment; max_size 0x0F0F0F0F minus size; length_error literal list<T> too long then throw; otherwise increment +8."),
            0x1000BEBF: (42, "library", "crt", "CRT vector destructor iterator; Start=base+stride*count; negative/zero count skip; reverse loop subtract stride, call thiscall destructor; RET16. Same complete checked pair EXE0x004045E2."),
            0x1000BEE9: (71, "library", "stl", "multimap<string,pointer> right rotate; Pivot left link, reparent its right subtree unless nil+2D, repair root/head or parent right/left; pivot.right=old, old.parent=pivot; RET4."),
            0x1000BF30: (54, "library", "stl", "multimap<string,pointer> iterator increment; Nil+2D guards; right subtree descend left to minimum, else climb parent while right-child; write iterator once on exit."),
            0x1000C131: (43, "library", "stl", "DllStlAllocator list<pointer> clear; Reset sentinel next/prev and size; follow old chain, destroy/free each node via allocator wrapper0x1000D2D0; exact pair EXE0x0040486A."),
            0x1000C15C: (69, "library", "stl", "multimap<string,pointer> left rotate; Mirror0x1000BEE9; nil+2D subtree guard, root/head repair, parent left/right repair; pivot.left=old; RET4."),
            0x1000C1A1: (22, "library", "stl", "DllStlAllocator list<pointer> tidy; Clear0x1000C131 then deallocate head through0x1000D2D0, zero head; same EXE0x004048F9."),
            0x1000C1B7: (87, "library", "stl", "list<pointer> sentinel allocation; Allocate12 through engine allocator, nullable placement stores next=self and prev=self, EH frame, return node; no application payload constructor."),
            0x1000C20E: (18, "generated", "cleanup", "list sentinel allocation catch; Saved allocation EBP-14 freed then _CxxThrowException(0,0), parent0x1000C1B7 with handler100201BA."),
            0x1000C221: (45, "library", "stl", "list<pointer> clear; Self-link head both directions, size0; walk old next links and free nodes, head retained. Pair EXE0x00403025."),
            0x1000C24E: (35, "library", "stl", "multimap<string,pointer> node destroy; Destroy string at node+C, conditional bit0 deallocation; returns node RET4. Node payload pointer+28 has no destructor."),
            0x1000C271: (23, "library", "stl", "list<pointer> tidy; Clear chain then bf_free head and zero head; EXE0x0040310C complete pair."),
            0x1000C2BC: (627, "library", "stl", "multimap<string,pointer> erase node; Nil+2D rejects invalid iterator with out_of_range literal; successor and transplant one/two-child cases; color+2C mirrored fixup via both rotates; string node teardown and decrement size; return successor. Complete branches0x1000C2C6..C52C read."),
            0x1000C52F: (63, "library", "stl", "multimap<string,pointer> recursive erase; Nil+2D stop; recurse right, destroy/free current string node, tail-walk left; pair EXE0x00404C30."),
            0x1000C56E: (38, "library", "stl", "multimap<string,pointer> clear; Erase root with0x1000C52F then self-link root/left/right and size0; pair EXE0x00404C6F."),
            0x1000C594: (83, "library", "stl", "multimap<string,pointer> erase range; Full begin/end range calls clear; other nonempty range increments iterator then erase saved node until last; write returned iterator; RET12."),
            0x1000C5E7: (45, "library", "stl", "multimap<string,pointer> tidy; Erase full range, free sentinel, zero head and size; all member teardown only."),
            0x1000C614: (36, "generated", "cleanup", "ConsoleObjects implicit destructor; Reverse member teardown: list+18 via1000C1A1, map+C via1000C5E7, Hash+0 clear10015F90 then bucket array delete; no authored side effects."),
            0x1000C640: (33, "library", "stl", "vector<string> size; Null first returns0; otherwise (last-first)/28 via magic0x92492493 signed divide, pair EXE0x004021A0."),
            0x1000C670: (70, "library", "stl", "vector<string> length error; Literal vector<T> too long; exception/logic_error/length_error construction then throw1001F402 with ThrowInfo10027EDC."),
            0x1000C6C0: (40, "library", "stl", "string fill; Forward assignment loop first!=last stride28, same value reference each time, RET4; pair EXE0x00409180."),
            0x1000C6F0: (54, "library", "stl", "string copy backward; Predecrement input/end and output by28, assign, stop at first, returns resulting output; empty returns initial output; RET8."),
            0x1000C730: (110, "library", "stl", "string uninitialized copy; EH frame; placement string copy10004C00 while first!=last, source/destination stride28; return destination, catch destroys prefix."),
            0x1000C79E: (34, "generated", "cleanup", "string uninitialized copy catch; Destroy constructed range EBP-18..EBP+8 stride28 via imported string destructor, then _CxxThrowException(0,0); EH handler100201D0 parent1000C730."),
            0x1000C7D0: (109, "library", "stl", "string uninitialized fill; EH frame; count-controlled placement copies from one string, stride28, zero count no construction; catch destroys prefix."),
            0x1000C83D: (34, "generated", "cleanup", "string uninitialized fill catch; Destroy constructed range EBP-18..EBP-14 stride28 then _CxxThrowException(0,0); EH handler100201E0 parent1000C7D0."),
            0x1000C860: (27, "library", "stl", "string uninitialized copy wrapper; Marshal first/last/destination plus allocator argument into1000C730; RET12, no authored operation."),
            0x1000C880: (37, "library", "stl", "string destroy range; Forward imported string destructor from first to last stride28; empty range skipped; RET8."),
            0x1000C8B0: (63, "library", "stl", "vector<string> tidy; Nullable first+4; destroy strings to last+8 stride28, bf_free first; zero first/last/end regardless; pair EXE0x00402E50."),
            0x1000C8F0: (47, "library", "stl", "string uninitialized fill wrapper; Marshal count/value/destination to1000C7D0 and return destination+count*28, RET12."),
            0x1000C920: (703, "library", "stl", "vector<string> fill insert; Count overflow/length_error; in-place spare capacity splits tail>count vs tail<=count, copy backward/fill; reallocation grows max(1.5*old,new), uninitialized-copy/fill/copy, destroys old range then installs pointer triple. Both EH catches destroy new prefix/free and rethrow."),
            0x1000CAEA: (34, "generated", "cleanup", "vector<string> realloc cleanup catch; 0x1000CAF5 destroys allocated prefix, 0x1000CAFB bf_free allocated block, then _CxxThrowException(0,0); parent1000C920 handler100201F0."),
            0x1000CBA4: (45, "generated", "cleanup", "vector<string> inplace insertion catch; Compute inserted-tail range with count*28; 0x1000CBC3 destroys that range, then _CxxThrowException(0,0); no allocation free. Parent1000C920 handler100201F0."),
            0x1000CC30: (115, "library", "stl", "vector<string> insert single; Save insertion offset/28 before reallocating fill insert(count1), rebase output iterator on new first; RET12."),
            0x1000CCB0: (138, "library", "stl", "vector<string> push_back; If size<capacity construct1 at last and advance28; otherwise insert one at end through1000CC30; RET4."),
            0x1000CD50: (111, "library", "stl", "DllStlAllocator list sentinel allocation; Allocate12 through1000D2C0, self-link next/prev with placement null tests; SEH cleanup; return head."),
            0x1000CDBF: (17, "generated", "cleanup", "DllStlAllocator list sentinel catch; Deallocate saved allocation via1000D2D0 then _CxxThrowException(0,0), parent1000CD50 handler10020200."),
            0x1000CE90: (103, "library", "stl", "multimap<string,pointer> lower_bound; Root+4, nil+2D; _stricmp(node key,input) <0 descends right else saves candidate and left; return head on no candidate."),
            0x1000CF00: (103, "library", "stl", "multimap<string,pointer> upper_bound; _stricmp(input,node key)<0 saves candidate and descends left; else right; nil/head exit."),
            0x1000CF70: (138, "library", "stl", "multimap<string,pointer> node allocation; Allocate48, placement null checks for three links zero; color+2C=black1, nil+2D=0; EH allocation cleanup; return node."),
            0x1000CFFA: (21, "generated", "cleanup", "multimap node allocation catch; Free saved allocation EBP-14, then _CxxThrowException(0,0); parent1000CF70 handler10020210."),
            0x10020B9A: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100303F8; fall through shared string-destructor IAT tail0x10020B9F (separate skip row); exact receiver constructed in0x1000E07E before PUSH callback at0x1000E0AB and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020BAF: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030418; fall through shared string-destructor IAT tail0x10020BB4 (separate skip row); exact receiver constructed in0x1000E7A9 before PUSH callback at0x1000E958 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020BBA: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030434; fall through shared string-destructor IAT tail0x10020BBF (separate skip row); exact receiver constructed in0x1000E7A9 before PUSH callback at0x1000E8F8 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020BC5: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030450; fall through shared string-destructor IAT tail0x10020BCA (separate skip row); exact receiver constructed in0x1000E7A9 before PUSH callback at0x1000E898 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020BD0: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003046C; fall through shared string-destructor IAT tail0x10020BD5 (separate skip row); exact receiver constructed in0x1000E7A9 before PUSH callback at0x1000E838 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020BDB: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030488; fall through shared string-destructor IAT tail0x10020BE0 (separate skip row); exact receiver constructed in0x1000E7A9 before PUSH callback at0x1000E7D8 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C06: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100304AC; fall through shared string-destructor IAT tail0x10020C0B (separate skip row); exact receiver constructed in0x1000ECF0 before PUSH callback at0x1000ED1D and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C1B: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100304CC; fall through shared string-destructor IAT tail0x10020C20 (separate skip row); exact receiver constructed in0x1000EE99 before PUSH callback at0x1000EEC6 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C30: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100304EC; fall through shared string-destructor IAT tail0x10020C35 (separate skip row); exact receiver constructed in0x1000EFF2 before PUSH callback at0x1000F059 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C46: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030510; fall through shared string-destructor IAT tail0x10020C4B (separate skip row); exact receiver constructed in0x1000F1A3 before PUSH callback at0x1000F232 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C51: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003052C; fall through shared string-destructor IAT tail0x10020C56 (separate skip row); exact receiver constructed in0x1000F1A3 before PUSH callback at0x1000F1D2 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C66: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030550; fall through shared string-destructor IAT tail0x10020C6B (separate skip row); exact receiver constructed in0x1000F401 before PUSH callback at0x1000F490 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C71: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003056C; fall through shared string-destructor IAT tail0x10020C76 (separate skip row); exact receiver constructed in0x1000F401 before PUSH callback at0x1000F430 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C86: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003058C; fall through shared string-destructor IAT tail0x10020C8B (separate skip row); exact receiver constructed in0x1000F612 before PUSH callback at0x1000F6A1 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020C91: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100305A8; fall through shared string-destructor IAT tail0x10020C96 (separate skip row); exact receiver constructed in0x1000F612 before PUSH callback at0x1000F641 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020CA6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100305C8; fall through shared string-destructor IAT tail0x10020CAB (separate skip row); exact receiver constructed in0x1000F7EB before PUSH callback at0x1000F87A and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020CB1: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100305E4; fall through shared string-destructor IAT tail0x10020CB6 (separate skip row); exact receiver constructed in0x1000F7EB before PUSH callback at0x1000F81A and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020CC6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030604; fall through shared string-destructor IAT tail0x10020CCB (separate skip row); exact receiver constructed in0x1000F9C4 before PUSH callback at0x1000FA53 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020CD1: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030620; fall through shared string-destructor IAT tail0x10020CD6 (separate skip row); exact receiver constructed in0x1000F9C4 before PUSH callback at0x1000F9F3 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020CE6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030640; fall through shared string-destructor IAT tail0x10020CEB (separate skip row); exact receiver constructed in0x1000FB9D before PUSH callback at0x1000FC2C and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020CF1: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003065C; fall through shared string-destructor IAT tail0x10020CF6 (separate skip row); exact receiver constructed in0x1000FB9D before PUSH callback at0x1000FBCC and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D06: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003067C; fall through shared string-destructor IAT tail0x10020D0B (separate skip row); exact receiver constructed in0x1000FD76 before PUSH callback at0x1000FE05 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D11: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030698; fall through shared string-destructor IAT tail0x10020D16 (separate skip row); exact receiver constructed in0x1000FD76 before PUSH callback at0x1000FDA5 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D26: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100306B8; fall through shared string-destructor IAT tail0x10020D2B (separate skip row); exact receiver constructed in0x1000FF5A before PUSH callback at0x1000FFE9 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D31: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100306D4; fall through shared string-destructor IAT tail0x10020D36 (separate skip row); exact receiver constructed in0x1000FF5A before PUSH callback at0x1000FF89 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D46: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100306F4; fall through shared string-destructor IAT tail0x10020D4B (separate skip row); exact receiver constructed in0x1001013E before PUSH callback at0x100101CD and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D51: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030710; fall through shared string-destructor IAT tail0x10020D56 (separate skip row); exact receiver constructed in0x1001013E before PUSH callback at0x1001016D and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D66: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030730; fall through shared string-destructor IAT tail0x10020D6B (separate skip row); exact receiver constructed in0x10010341 before PUSH callback at0x100103D0 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D71: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003074C; fall through shared string-destructor IAT tail0x10020D76 (separate skip row); exact receiver constructed in0x10010341 before PUSH callback at0x10010370 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D86: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003076C; fall through shared string-destructor IAT tail0x10020D8B (separate skip row); exact receiver constructed in0x10010525 before PUSH callback at0x100105B4 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020D91: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030788; fall through shared string-destructor IAT tail0x10020D96 (separate skip row); exact receiver constructed in0x10010525 before PUSH callback at0x10010554 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020DA6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100307A8; fall through shared string-destructor IAT tail0x10020DAB (separate skip row); exact receiver constructed in0x10010675 before PUSH callback at0x100106A2 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020DF2: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100307D8; fall through shared string-destructor IAT tail0x10020DF7 (separate skip row); exact receiver constructed in0x10010D59 before PUSH callback at0x10010DE8 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020DFD: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100307F4; fall through shared string-destructor IAT tail0x10020E02 (separate skip row); exact receiver constructed in0x10010D59 before PUSH callback at0x10010D88 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E13: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030818; fall through shared string-destructor IAT tail0x10020E18 (separate skip row); exact receiver constructed in0x10011039 before PUSH callback at0x10011068 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E29: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003083C; fall through shared string-destructor IAT tail0x10020E2E (separate skip row); exact receiver constructed in0x10011249 before PUSH callback at0x10011278 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E3F: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030860; fall through shared string-destructor IAT tail0x10020E44 (separate skip row); exact receiver constructed in0x100114B3 before PUSH callback at0x100114E2 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E55: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030884; fall through shared string-destructor IAT tail0x10020E5A (separate skip row); exact receiver constructed in0x100116D2 before PUSH callback at0x10011701 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E6B: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100308A4; fall through shared string-destructor IAT tail0x10020E70 (separate skip row); exact receiver constructed in0x100118CC before PUSH callback at0x100118F9 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E80: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100308C4; fall through shared string-destructor IAT tail0x10020E85 (separate skip row); exact receiver constructed in0x10011A7C before PUSH callback at0x10011AA9 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020E96: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x100308E4; fall through shared string-destructor IAT tail0x10020E9B (separate skip row); exact receiver constructed in0x10011BF2 before PUSH callback at0x10011C1F and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020EAC: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030904; fall through shared string-destructor IAT tail0x10020EB1 (separate skip row); exact receiver constructed in0x10011D68 before PUSH callback at0x10011D95 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020EC2: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030924; fall through shared string-destructor IAT tail0x10020EC7 (separate skip row); exact receiver constructed in0x10011F3D before PUSH callback at0x10011F6A and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020EEE: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003095C; fall through shared string-destructor IAT tail0x10020EF3 (separate skip row); exact receiver constructed in0x1001244D before PUSH callback at0x1001247A and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020F04: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003097C; fall through shared string-destructor IAT tail0x10020F09 (separate skip row); exact receiver constructed in0x1001257E before PUSH callback at0x100125AB and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020F1A: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x1003099C; fall through shared string-destructor IAT tail0x10020F1F (separate skip row); exact receiver constructed in0x100126C3 before PUSH callback at0x100126F0 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10020FF6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030A88; fall through shared string-destructor IAT tail0x10020FFB (separate skip row); exact receiver constructed in0x1001488B before PUSH callback at0x100148B8 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x1002100C: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030AAC; fall through shared string-destructor IAT tail0x10021011 (separate skip row); exact receiver constructed in0x10014A75 before PUSH callback at0x10014B04 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10021017: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030AC8; fall through shared string-destructor IAT tail0x1002101C (separate skip row); exact receiver constructed in0x10014A75 before PUSH callback at0x10014AA4 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x1002102D: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030AE8; fall through shared string-destructor IAT tail0x10021032 (separate skip row); exact receiver constructed in0x10014C40 before PUSH callback at0x10014C6D and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10021043: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030B08; fall through shared string-destructor IAT tail0x10021048 (separate skip row); exact receiver constructed in0x10014D73 before PUSH callback at0x10014DA0 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10021059: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030B28; fall through shared string-destructor IAT tail0x1002105E (separate skip row); exact receiver constructed in0x10014ED9 before PUSH callback at0x10014F68 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10021064: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030B44; fall through shared string-destructor IAT tail0x10021069 (separate skip row); exact receiver constructed in0x10014ED9 before PUSH callback at0x10014F08 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x1002107A: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030B64; fall through shared string-destructor IAT tail0x1002107F (separate skip row); exact receiver constructed in0x100150A1 before PUSH callback at0x10015130 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10021085: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x10030B80; fall through shared string-destructor IAT tail0x1002108A (separate skip row); exact receiver constructed in0x100150A1 before PUSH callback at0x100150D0 and CALL atexit0x1001F657. Original body range is5 bytes, shared tail6 bytes."),
            0x10001000: (83, "library", "stl", "logic_error constructor; exception default import; string copy at +0xC; table 0x10022290"),
            0x10001060: (84, "library", "stl", "logic_error destructor; table 0x10022290; string +0xC destruction then exception destructor imports"),
            0x100010C0: (14, "library", "stl", "logic_error::what; string +0xC c_str; capacity +0x24 <16 selects inline +0x10 else heap"),
            0x100010F0: (25, "library", "stl", "length_error constructor; logic_error 0x10001000 then table 0x10022298"),
            0x10001130: (11, "library", "stl", "length_error destructor; table 0x10022298 then tail jump logic_error destructor"),
            0x10001140: (50, "library", "crt", "vector constructor iterator; negative count exits; count calls callback with ECX element and adds stride; ret 0x10"),
            0x10001790: (112, "library", "stl", "vector length-error throw; vector<T> too long literal 0x100222C4; length_error throw descriptor 0x10027EDC"),
            0x10001810: (25, "library", "stl", "istream sentry base destructor; stream virtual-base adjustment; nullable streambuf mutex unlock import"),
            0x10001830: (89, "library", "stl", "logic_error copy constructor; exception copy then string +0xC copy; table 0x10022290"),
            0x10001890: (250, "library", "stl", "use_facet<ctype<char>>; locale id lock, _Getfacet/_Getcat, bad_cast, facet Incref/Register imports"),
            0x10001990: (123, "library", "stl", "operator+(string,string); string copy then += string; hidden result copy; temporary destruction"),
            0x10001A10: (123, "library", "stl", "operator+(char const*,string); literal string construction then += string; hidden result copy and temporary destruction"),
            0x10001A90: (123, "library", "stl", "operator+(string,char const*); string copy then += literal; hidden result copy and temporary destruction"),
            0x10001B10: (31, "library", "stl", "fill pointer range; copy one dword value into each slot; ECX/EDX range, ret 4"),
            0x10001B30: (101, "library", "stl", "istream sentry constructor; nullable streambuf lock then imported _Ipfx(skipws); records Boolean at +4"),
            0x10001BA0: (131, "library", "stl", "ostream sentry constructor; streambuf lock; good-state tied stream flush; Boolean state"),
            0x10001C30: (103, "library", "stl", "ostream sentry destructor; uncaught_exception check, _Osfx, nullable streambuf mutex unlock"),
            0x10001CC0: (265, "library", "stl", "operator>>(istream,string); sentry, use_facet, width/max_size, sgetc/snextc, whitespace mask 0x48 and append; continuation 0x10001DF2"),
            0x10001DC9: (38, "library", "stl", "string extraction catch; sets badbit with ios_base::clear(state,true); returns EH continuation 0x10001DEF"),
            0x10001DF2: (109, "library", "stl", "string extraction continuation; resets width; empty extraction failbit; merges state; unlocks streambuf"),
            0x10001E60: (338, "library", "stl", "operator<<(ostream,string); sentry, width/padding, adjustfield 0x1C0==0x40, sputc loops; continuation 0x10001FDB"),
            0x10001FB2: (38, "library", "stl", "string insertion catch; sets badbit with ios_base::clear(state,true); returns continuation 0x10001FD8"),
            0x10001FDB: (120, "library", "stl", "string insertion continuation; merges stream state; uncaught_exception/_Osfx; streambuf unlock"),
            0x10002060: (33, "library", "stl", "copy_backward pointer range; dword stride, memmove to destination minus byte count"),
            0x10002090: (43, "library", "stl", "copy pointer range; dword stride memmove and return destination plus byte count"),
            0x100020C0: (44, "library", "stl", "uninitialized_fill_n pointer values; counted dword stores; returns destination plus count*4"),
            0x100020F0: (479, "library", "stl", "vector<instance*> fill insertion; alias value copy; max_size 0x3FFFFFFF; 1.5x growth, allocation and both in-place tail cases"),
            0x100022D0: (77, "library", "stl", "vector<instance*>::push_back; direct store and end+4 with spare capacity; otherwise fill insertion 0x100020F0(count=1)"),
            0x10004AB0: (106, "library", "stl", "vector length-error throw; vector<T> too long at 0x100222C4; length_error descriptor 0x10027EDC"),
            0x10004B20: (106, "library", "stl", "deque length-error throw; deque<T> too long at 0x10022DE8; length_error descriptor 0x10027EDC"),
            0x10004B90: (65, "library", "stl", "allocator<string>::construct helper; null placement guard then imported string copy; EH registration"),
            0x10004BE0: (29, "library", "stl", "fill byte range; read one byte value and store until ECX==EDX; ret 4"),
            0x10004C00: (18, "library", "stl", "allocator<string>::construct forwarding overload; stack arguments to ECX/EDX; calls 0x10004B90"),
            0x10004C20: (58, "library", "stl", "deque<string>::pop_front; destroys front string, wraps map offset, decrements size, resets offset when empty"),
            0x10004C60: (73, "library", "stl", "vector<byte> allocation helper; zero pointer triple; count-zero refusal; allocate count bytes and set capacity"),
            0x10004CB0: (126, "library", "stl", "deque<string> tidy; destroy strings from back, delete every block then map; reset map and map size"),
            0x10004D40: (34, "library", "stl", "copy byte range; memmove and return destination plus last-first; ret 0xC"),
            0x10004D70: (39, "library", "stl", "uninitialized_copy<byte>; null placement guard, byte copy and source/destination increments; ret 0xC"),
            0x10004DA0: (5, "library", "stl", "deque<string> destructor forwarding tail jump to tidy 0x10004CB0"),
            0x10004DB0: (45, "library", "stl", "uninitialized_fill_n<byte>; count byte stores, returns advanced destination"),
            0x10004DE0: (324, "library", "stl", "deque<string> grow map; 1.5x or minimum 8 growth, max_size 0x9249249, wrapped pointer copies and zero-filled unused slots"),
            0x10004F30: (436, "library", "stl", "vector<byte> fill insert; alias byte copy, overflow/max_size, 1.5x reallocation, memmove and both in-place cases"),
            0x10005130: (42, "library", "stl", "vector<byte> tidy/destructor; delete first then zero pointer triple +4/+8/+0xC"),
            0x10005160: (89, "library", "stl", "deque<string>::push_back; map grow, wrap, allocate 0x1C string block if absent, placement copy, increment count"),
            0x100051C0: (310, "library", "stl", "vector<byte>::operator=; self/empty checks, capacity reuse or allocate, copy and update end"),
            0x10005330: (74, "library", "stl", "vector<byte>::push_back; capacity fast path byte store; otherwise 0x10004F30 count 1"),
            0x10005380: (157, "library", "stl", "vector<byte> copy constructor; zero triple, allocate source byte count, uninitialized copy 0x10004D70; catch 0x1000541D"),
            0x1000541D: (17, "library", "stl", "vector<byte> copy-constructor catch; tidy 0x10005130 then _CxxThrowException(0,0)"),
            0x10005430: (53, "library", "stl", "copy_backward<ChannelArray>; reverse 0x10 strides, vector assignment 0x100051C0"),
            0x10005470: (39, "library", "stl", "fill<ChannelArray>; forward 0x10 strides, same vector assignment value"),
            0x100054A0: (108, "library", "stl", "uninitialized_copy<ChannelArray>; 0x10 strides, placement vector copy 0x10005380, catch 0x100054F7"),
            0x100054F7: (51, "library", "stl", "ChannelArray uninitialized-copy catch; destroy initialized prefix, delete byte buffers, rethrow"),
            0x10005540: (107, "library", "stl", "uninitialized_fill_n<ChannelArray>; counted 0x10 placement vector copies, catch 0x10005598"),
            0x10005598: (51, "library", "stl", "ChannelArray uninitialized-fill catch; destroy initialized prefix, delete byte buffers, rethrow"),
            0x100055E0: (42, "library", "stl", "vector<ChannelArray> uninitialized-fill forwarding overload; 0x10005540, returns destination+count*0x10"),
            0x10005610: (36, "library", "stl", "destroy ChannelArray range; 0x10005130 per element, forward stride 0x10"),
            0x10005640: (565, "library", "stl", "vector<ChannelArray> fill insert; alias vector copy, max_size 0xFFFFFFF, growth and both in-place cases; catches 0x100057B2/0x10005836"),
            0x100057B2: (34, "library", "stl", "ChannelArray fill-insert reallocation catch; destroy initialized prefix, free allocation, rethrow"),
            0x10005836: (35, "library", "stl", "ChannelArray fill-insert in-place catch; destroy shifted initialized tail then rethrow"),
            0x100058C0: (62, "library", "stl", "vector<ChannelArray> tidy; nested byte-vector destruction at stride 0x10, delete outer storage and zero triple"),
            0x10005910: (100, "library", "stl", "vector<ChannelArray>::push_back; placement fill one with capacity; otherwise fill insertion 0x10005640"),
            0x10005980: (49, "generated", "implicit-destructor", "VOIP::ClientData; byte vector +0x24 then nested vector +0x10 destroyed; only member teardown"),
            0x100059C0: (25, "library", "stl", "out_of_range constructor; logic_error constructor 0x10001000 then table 0x10023104"),
            0x10005A00: (11, "library", "stl", "out_of_range destructor; table 0x10023104 then logic_error destructor tail jump"),
            0x10005A10: (25, "library", "stl", "client-map _Max; right links +8 until node nil flag +0x49"),
            0x10005A30: (27, "library", "stl", "client-map _Min; left links +0 until node nil flag +0x49"),
            0x10005A50: (81, "library", "stl", "client-map iterator decrement; nil header to rightmost; left subtree max or parent ascent"),
            0x10005AB0: (75, "library", "stl", "client-map iterator increment; right subtree min or parent ascent; nil flag +0x49"),
            0x10005B00: (78, "library", "stl", "client-map left rotation; right child lifted, parent/root links rewritten, nil guard +0x49"),
            0x10005B50: (82, "library", "stl", "client-map right rotation; left child lifted, parent/root links rewritten, nil guard +0x49"),
            0x10005BB0: (55, "library", "stl", "client-map node allocation; 0x4C bytes; three null links; black +0x48 and non-nil +0x49"),
            0x10005BF0: (95, "library", "stl", "distance client-map iterators; count increments while advancing right subtree min or parent ascent"),
            0x10005C50: (102, "library", "stl", "client-map find; unsigned-short lower_bound, key-equality test, return header on absence"),
            0x10005CC0: (99, "library", "stl", "client-map equal_range; unsigned-short upper_bound and lower_bound walks; returns iterator pair"),
            0x100060D0: (108, "library", "stl", "uninitialized_copy<ChannelArray> vector copy overload; placement copy, 0x10 strides, catch 0x10006127"),
            0x10006127: (51, "library", "stl", "vector-copy uninitialized range catch; destroy byte buffers in constructed prefix; rethrow"),
            0x10006170: (166, "library", "stl", "vector<ChannelArray> copy constructor; allocate count*0x10, max_size 0xFFFFFFF, uninitialized_copy 0x100060D0"),
            0x10006216: (17, "library", "stl", "vector<ChannelArray> copy-constructor catch; tidy 0x100058C0 then rethrow"),
            0x10006230: (133, "generated", "implicit-copy-constructor", "VOIP::ClientData; scalar fields +0/+4/+8/+0xA/+0xC, deep vectors +0x10/+0x24, selector +0x20, multi +0x34"),
            0x100062C0: (49, "generated", "implicit-destructor", "pair<unsigned short const,ClientData>; ClientData byte vector +0x28 then nested vector +0x14 teardown"),
            0x10006300: (49, "library", "stl", "client-map node value destruction; byte vector +0x34 then nested vector +0x20; no node unlinking"),
            0x10006340: (136, "library", "stl", "client-map node copy allocation; 0x4C bytes, three links, key, ClientData deep copy and color/nil; catch 0x100063C8"),
            0x100063C8: (21, "library", "stl", "client-map node-construction catch; delete failed node allocation then rethrow"),
            0x100063E0: (491, "library", "stl", "client-map insert-and-rebalance; max_size 0x4444443, node allocation 0x10006340, root/min/max links, red-black recolor/rotations"),
            0x100065D0: (188, "library", "stl", "client-map unique insertion; unsigned-short key walk, predecessor check; duplicate returns false, fresh insert 0x100063E0"),
            0x10006690: (60, "library", "stl", "client-map erase subtree; recursive right branch, left iteration, ClientData teardown and node delete"),
            0x100066D0: (772, "library", "stl", "client-map erase iterator; invalid iterator out_of_range, successor transplant, red-black fixup, value/node destruction, decrement count"),
            0x10006A00: (177, "library", "stl", "client-map erase range; full-range subtree fast path resets header/count; otherwise iterator erasure loop"),
            0x10006AC0: (84, "library", "stl", "client-map erase key; equal_range 0x10005CC0, distance 0x10005BF0, erase range 0x10006A00, returns count"),
            0x10007650: (27, "library", "stl", "channel-map _Min; left links until nil flag +0x21"),
            0x10007670: (72, "generated", "scalar-deleting-destructor", "CDebugRoutingState; stream close/delete and null, flag bit 0 conditionally deletes this, returns this, ret 4"),
            0x100076F0: (75, "library", "stl", "channel-map iterator increment; right subtree min or parent ascent; nil flag +0x21"),
            0x10007CA0: (25, "library", "stl", "channel-map _Max; right links until nil flag +0x21"),
            0x10007CC0: (82, "library", "stl", "channel-map right rotation; left child lifted, nil guard, parent/root relink"),
            0x10007D20: (112, "library", "stl", "vector<ushort> length-error throw; vector<T> too long, length_error descriptor 0x10027EDC"),
            0x10007DA0: (81, "library", "stl", "channel-map iterator decrement; nil header to rightmost, left subtree max or parent ascent"),
            0x10007E00: (33, "library", "stl", "fill<ushort*>; repeated word value at stride 2, ret 4"),
            0x10007E30: (78, "library", "stl", "channel-map left rotation; right child lifted, nil guard, parent/root relink"),
            0x10007E80: (55, "library", "stl", "channel-map node allocation; 0x24 bytes, three null links, black +0x20/non-nil +0x21"),
            0x10007EC0: (38, "library", "stl", "copy<ushort*>; two-byte stride memmove and advanced destination result"),
            0x10007EF0: (40, "library", "stl", "uninitialized_copy<ushort>; nullable placement word store, two-byte increments"),
            0x10007F20: (101, "library", "stl", "channel-map find; unsigned-byte lower_bound and equality check; header on absence"),
            0x10007F90: (46, "library", "stl", "uninitialized_fill_n<ushort>; counted word stores; destination+count*2"),
            0x10007FC0: (471, "library", "stl", "vector<ushort> fill insertion; alias word copy, max_size 0x7FFFFFFF, 1.5x growth, both in-place tail branches"),
            0x10008500: (42, "generated", "implicit-destructor", "pair<unsigned char const,SessionIdArray>; vector first +8 delete and zero pointer triple"),
            0x10008530: (42, "library", "stl", "channel-map node value destruction; vector first +0x14 delete and zero triple"),
            0x10008560: (77, "library", "stl", "vector<ushort>::push_back; capacity fast path word store, otherwise fill-insert one 0x10007FC0"),
            0x100085B0: (163, "library", "stl", "vector<ushort> copy constructor; max_size 0x7FFFFFFF, allocate count*2, uninitialized_copy 0x10007EF0; catch 0x10008653"),
            0x10008653: (17, "library", "stl", "vector<ushort> copy catch; tidy 0x10005130 (same pointer triple), rethrow"),
            0x10008670: (723, "library", "stl", "channel-map erase iterator; out_of_range on nil, successor transplant, red-black fixup with color +0x20, vector/node destruction"),
            0x10008950: (60, "library", "stl", "channel-map erase subtree; recursive right branch, iterative left, vector value teardown and node delete"),
            0x10008990: (134, "library", "stl", "channel-map node copy allocation; 0x24 bytes, links, byte key, deep SessionIdArray copy, color/nil; catch 0x10008A16"),
            0x10008A16: (21, "library", "stl", "channel-map node-construction catch; delete failed allocation and rethrow"),
            0x10008A30: (491, "library", "stl", "channel-map insert-and-rebalance; max_size 0xCCCCCCB, allocation 0x10008990, header extrema, red-black recolor and rotations"),
            0x10008C20: (177, "library", "stl", "channel-map erase range; whole-map subtree fast path resets header/count or iterator erase loop"),
            0x10008CE0: (185, "library", "stl", "channel-map unique insertion; unsigned-byte key search and predecessor check; duplicate false, otherwise insert 0x10008A30"),
            0x1000ADB0: (49, "library", "md5", "RSA/GameSpy MD5Print; sixteen digest bytes formatted with %02x via sprintf, output stride 2; MD5Digest calls at 0x1000B880"),
            0x1000ADF0: (2230, "library", "md5", "RSA MD5Transform; 64-byte little-endian decode, four Boolean/rotate rounds from D76AA478/E8C7B756 through EB86D391, add four state words; matching upstream md5c.c available"),
            0x1000B6B0: (188, "library", "md5", "RSA MD5Update; bit-count carry +0x10/+0x14, buffer +0x18, 64-byte blocks through 0x1000ADF0 and residual copy"),
            0x1000B770: (186, "library", "md5", "RSA MD5Final; save eight-byte bit count, pad to 56 modulo 64 via PADDING 0x1002C1F0, update twice, encode sixteen digest bytes, zero 0x58-byte context"),
            0x1000B830: (99, "library", "md5", "RSA/GameSpy MD5Digest; inlined MD5Init 67452301/EFCDAB89/98BADCFE/10325476, update 0x1000B6B0, final 0x1000B770, hex print 0x1000ADB0; caller InitChallengeString 0x10002E40"),
            0x1001FC03: (10, "generated", "eh-handler", "FuncInfo 0x10027D08 (EH3, 7 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B84"),
            0x1001FC15: (10, "generated", "eh-handler", "FuncInfo 0x10027D3C (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B88"),
            0x1001FC2A: (10, "generated", "eh-handler", "FuncInfo 0x10027D60 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B8C"),
            0x1001FC4A: (10, "generated", "eh-handler", "FuncInfo 0x10027D8C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B90"),
            0x1001FC5C: (10, "generated", "eh-handler", "FuncInfo 0x10027DB0 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B94"),
            0x1001FC6E: (10, "generated", "eh-handler", "FuncInfo 0x10027DE4 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B98"),
            0x1001FC80: (10, "generated", "eh-handler", "FuncInfo 0x10027E18 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027B9C"),
            0x1001FCA6: (10, "generated", "eh-handler", "FuncInfo 0x10027E5C (EH3, 5 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BA0"),
            0x1001FCC2: (10, "generated", "eh-handler", "FuncInfo 0x10027EFC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BA4"),
            0x1001FCD9: (10, "generated", "eh-handler", "FuncInfo 0x10027CB4 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BA8"),
            0x1001FCF9: (10, "generated", "eh-handler", "FuncInfo 0x10027F58 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BAC"),
            0x1001FD33: (10, "generated", "eh-handler", "FuncInfo 0x10027F84 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BB0"),
            0x1001FD48: (10, "generated", "eh-handler", "FuncInfo 0x10027FA8 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BB4"),
            0x1001FD71: (10, "generated", "eh-handler", "FuncInfo 0x10028008 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BB8"),
            0x1001FD90: (10, "generated", "eh-handler", "FuncInfo 0x10028068 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BBC"),
            0x1001FDA9: (10, "generated", "eh-handler", "FuncInfo 0x1002809C (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BC0"),
            0x1001FDC7: (10, "generated", "eh-handler", "FuncInfo 0x10028130 (EH3, 15 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BC4"),
            0x1001FE04: (10, "generated", "eh-handler", "FuncInfo 0x1002816C (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BC8"),
            0x1001FE41: (10, "generated", "eh-handler", "FuncInfo 0x100281A8 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BCC"),
            0x1001FE54: (10, "generated", "eh-handler", "FuncInfo 0x100281CC (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BD0"),
            0x1001FE70: (10, "generated", "eh-handler", "FuncInfo 0x100281F8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BD4"),
            0x1001FE92: (10, "generated", "eh-handler", "FuncInfo 0x100282AC (EH3, 19 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BD8"),
            0x1001FEB2: (10, "generated", "eh-handler", "FuncInfo 0x100282D8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BDC"),
            0x1001FED1: (10, "generated", "eh-handler", "FuncInfo 0x100282FC (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BE0"),
            0x1001FEE0: (10, "generated", "eh-handler", "FuncInfo 0x1002834C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BE4"),
            0x1001FF01: (10, "generated", "eh-handler", "FuncInfo 0x100283A4 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BE8"),
            0x1001FF21: (10, "generated", "eh-handler", "FuncInfo 0x100283FC (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BEC"),
            0x1001FF38: (10, "generated", "eh-handler", "FuncInfo 0x10028488 (EH3, 5 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BF0"),
            0x1001FF61: (10, "generated", "eh-handler", "FuncInfo 0x100284E0 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BF4"),
            0x1001FF70: (10, "generated", "eh-handler", "FuncInfo 0x10028530 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BF8"),
            0x1001FF8B: (10, "generated", "eh-handler", "FuncInfo 0x10028554 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027BFC"),
            0x1001FFB1: (10, "generated", "eh-handler", "FuncInfo 0x100285AC (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C00"),
            0x1001FFD3: (10, "generated", "eh-handler", "FuncInfo 0x10028600 (EH3, 7 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C04"),
            0x1001FFF2: (10, "generated", "eh-handler", "FuncInfo 0x10028668 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C08"),
            0x1002001A: (10, "generated", "eh-handler", "FuncInfo 0x100286A4 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C0C"),
            0x1002002D: (10, "generated", "eh-handler", "FuncInfo 0x100286C8 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C10"),
            0x10020064: (10, "generated", "eh-handler", "FuncInfo 0x1002871C (EH3, 7 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C14"),
            0x10020093: (10, "generated", "eh-handler", "FuncInfo 0x10028748 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C18"),
            0x100200B4: (10, "generated", "eh-handler", "FuncInfo 0x10028784 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C1C"),
            0x100200D0: (10, "generated", "eh-handler", "FuncInfo 0x100287E0 (EH3, 8 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C20"),
            0x100200E0: (10, "generated", "eh-handler", "FuncInfo 0x10028830 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C24"),
            0x10020102: (10, "generated", "eh-handler", "FuncInfo 0x1002885C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C28"),
            0x10020121: (10, "generated", "eh-handler", "FuncInfo 0x100288B4 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C2C"),
            0x10020148: (10, "generated", "eh-handler", "FuncInfo 0x100288E8 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C30"),
            0x1002016E: (10, "generated", "eh-handler", "FuncInfo 0x1002890C (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C34"),
            0x10020186: (10, "generated", "eh-handler", "FuncInfo 0x10028930 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C38"),
            0x10020198: (10, "generated", "eh-handler", "FuncInfo 0x10028974 (EH3, 5 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C3C"),
            0x100201B0: (10, "generated", "eh-handler", "FuncInfo 0x100289C4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C40"),
            0x100201BA: (10, "generated", "eh-handler", "FuncInfo 0x10028A14 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C44"),
            0x100201D0: (10, "generated", "eh-handler", "FuncInfo 0x10028A64 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C48"),
            0x100201E0: (10, "generated", "eh-handler", "FuncInfo 0x10028AB4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C4C"),
            0x100201F0: (10, "generated", "eh-handler", "FuncInfo 0x10028B38 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C50"),
            0x10020200: (10, "generated", "eh-handler", "FuncInfo 0x10028B88 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C54"),
            0x10020210: (10, "generated", "eh-handler", "FuncInfo 0x10028BD8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C58"),
            0x1002021A: (10, "generated", "eh-handler", "FuncInfo 0x10028C28 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C5C"),
            0x10020230: (10, "generated", "eh-handler", "FuncInfo 0x10028C78 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C60"),
            0x10020240: (10, "generated", "eh-handler", "FuncInfo 0x10028CC8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C64"),
            0x10020250: (10, "generated", "eh-handler", "FuncInfo 0x10028D18 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C68"),
            0x10020260: (10, "generated", "eh-handler", "FuncInfo 0x10028D68 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C6C"),
            0x10020270: (10, "generated", "eh-handler", "FuncInfo 0x10028DB8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C70"),
            0x10020280: (10, "generated", "eh-handler", "FuncInfo 0x10028E08 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C74"),
            0x10020290: (10, "generated", "eh-handler", "FuncInfo 0x10028E58 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C78"),
            0x100202A0: (10, "generated", "eh-handler", "FuncInfo 0x10028EA8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C7C"),
            0x100202B0: (10, "generated", "eh-handler", "FuncInfo 0x10028EF8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C80"),
            0x100202C0: (10, "generated", "eh-handler", "FuncInfo 0x10028F48 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C84"),
            0x100202D0: (10, "generated", "eh-handler", "FuncInfo 0x10028F98 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C88"),
            0x100202E0: (10, "generated", "eh-handler", "FuncInfo 0x10028FE8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C8C"),
            0x100202F0: (10, "generated", "eh-handler", "FuncInfo 0x10029038 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C90"),
            0x10020300: (10, "generated", "eh-handler", "FuncInfo 0x10029088 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C94"),
            0x10020310: (10, "generated", "eh-handler", "FuncInfo 0x100290D8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x1001F3A6; SafeSEH slot 0x10027C98"),
        }),
    "BF2VoipServer.exe": (
        "f56d6eb2d4010866f5e1b86345954da515201f3dd9a1ae0563db917492ec3a1a", {
            0x00408DE0: (34, "generated", "scalar-deleting-destructor", "IClassManager scalar deleting destructor; Base vptr4242A8, flags&1 deallocate40F6E0, receiver RET4. Listing SHA256 0899a21f9645a75fb53637ec642d951434c690253cdcf350812d406355eb9b92."),
            0x00408E60: (31, "library", "stl", "vector<ClassInfo> size; vector<ClassInfo> size: null begin0 else (end-begin)/28. Listing SHA256 5416100c610f3a1ba60271e93e1239e9cd0762e1d1280fd7ac8a857d861c65f3."),
            0x00408EE0: (24, "library", "stl", "less<string>; less<string>: forwarding imported lexicographic operator<, two arguments. Listing SHA256 43a733db9fde1a1e68612083928b9fb2290a4276e6dc09b7979e095fc301a5b3."),
            0x00408F00: (70, "library", "stl", "vector length_error; vector length_error: literal vector<T> too long, exception and string copy construction, tables423848/50, ThrowInfo428DC8, _CxxThrowException. Listing SHA256 7a0868e40de137cbb6ae5a3c62efcbb5ef65036b3c85d580607e8a32325d6f90."),
            0x00408FB0: (81, "library", "stl", "map decrement nil2D; map decrement nil2D: header right, else maximum left subtree or climb until not left child. Listing SHA256 7b0e458f6d5460d00c53ca80338292a55d22814868445e9b194aaca3fbc6224a."),
            0x00409010: (25, "library", "stl", "map maximum nil15; map maximum nil15: right8 chain while child nonnil, result previous node. Listing SHA256 9d184309832b066f7a764b3e7e891a3fc5e1e52fd1267344b0c5675b62b0efaa."),
            0x00409030: (27, "library", "stl", "map minimum nil15; map minimum nil15: left0 chain while child nonnil, result previous node. Listing SHA256 c6ff4d1b9768259acaaa53a7396ed7b3570e200e20cc85103ce3c53fa8162635."),
            0x00409050: (81, "library", "stl", "map decrement nil15; map decrement nil15: header right, maximum left subtree or parent climb. Listing SHA256 91def08b4da235951d3de87b8c5cc3681db11e07a3cf6d5139a9d370e89ff178."),
            0x004090B0: (75, "library", "stl", "map increment nil15; map increment nil15: minimum right subtree or climb until not right child; header unchanged. Listing SHA256 fd1debce25c962323caf2e643cf238b8344342d3d6e8c3b5824505da88adc24d."),
            0x00409100: (50, "library", "stl", "map<unsigned,unsigned> node construction; map<unsigned,unsigned> node construction: links0/4/8, pair words C/10, color14 input, nil15=0. Listing SHA256 f2d6dfd2433d584738be97db19949cb7edece29d907896e93fcd771de7f7cfe7."),
            0x00409140: (60, "library", "stl", "fill<ClassInfo>; fill<ClassInfo>: stride28; two words, string assignment+8, server word+24. Listing SHA256 ea9f7ac42eaed114e3481c442ff165e89b1eb1cf0e57375358c97bbcf37284cd."),
            0x004091B0: (74, "library", "stl", "copy<ClassInfo>; copy<ClassInfo>: forward stride28, all fields with string assignment, return destination end. Listing SHA256 3bd2cffb03f65b23908c5d45bf1f8e4fb247afb11e000a1fa03c1b7bef3ad4bf."),
            0x00409200: (75, "library", "stl", "copy_backward<ClassInfo>; copy_backward<ClassInfo>: decrement source/destination28 before all-field assignment, return destination begin. Listing SHA256 947a67cdca16ededbeb8781c198d7c12c25396f2318fbd97f88b6685c6455ef8."),
            0x004092F0: (65, "library", "stl", "map upper_bound string nil2D; map upper_bound string nil2D: imported string< input,node; left candidate else right. Listing SHA256 bfc9ac160bbece03d2041da247745d4e646d215e1cb28faf7a03267ae38383ec."),
            0x00409340: (87, "library", "stl", "map<string,SingletonInfo> node construction; map<string,SingletonInfo> node construction: links, deep string key+C, four mapped words28..34, color38, nil39=0. Listing SHA256 243798767a08b8010f42933103fc97b87e05193f5554c31c4630784dd465e5c8."),
            0x004093A0: (50, "library", "stl", "allocator<ClassInfo>; allocator<ClassInfo>::construct: nullable destination, two words, deep string+8, server+24. Listing SHA256 a20167a4f38e78a10309fbaa68244d42bb7a6343d86ceadc1689079b50afeafb."),
            0x00409490: (117, "library", "stl", "map<unsigned,string> node allocation30; map<unsigned,string> node allocation30: nullable constructor40CDE0, saved allocation catch409505. Listing SHA256 a6b1aef9333777c786f0c77517beb81eba7ff68e9de9f86150270517a5ce10cf."),
            0x00409505: (21, "generated", "cleanup", "container allocation catch; Parent00409490 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 61b7d8f255da5ed868e42bde89cbcb4d2c155565e94784ae705a48fc4cd74ee1."),
            0x00409520: (117, "library", "stl", "map<string,pointer> node allocation30; map<string,pointer> node allocation30: nullable constructor40E020, catch409595. Listing SHA256 eb686770b50c506cff7e82c33d2bf28e16b9cabc9e39b3999c0e5c76e3bf7d4b."),
            0x00409595: (21, "generated", "cleanup", "container allocation catch; Parent00409520 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 224929b82b5b4b756e5273f76f12b08ece2563b2542df5edaf0255e4d2f4121f."),
            0x004095B0: (645, "library", "stl", "map<unsigned,unsigned> erase; map<unsigned,unsigned> erase: invalid nil15 throws; successor/splice/root/extrema, mirrored red-black sibling fixup via408F50/409290; free, decrement nonzero size; successor output. Listing SHA256 8260bf970c42e43e5089fb66d4ce196dea3df1c705f42c2a151a2b52c285deb5."),
            0x00409840: (138, "library", "stl", "map<unsigned,unsigned> sentinel allocation18; map<unsigned,unsigned> sentinel allocation18: nullable three links0, color14=1,nil15=0, catch4098CA. Listing SHA256 3b04c5a8de24c4a9be5f7aebe525b3fcf922c6f38aa1dbc3ac9be2e11437424f."),
            0x004098CA: (21, "generated", "cleanup", "container allocation catch; Parent00409840 saved allocation EBP-18 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 fb89f66b09e80b6870a54b314c0e7256312fddfb0744f60952a96495e08b93f4."),
            0x004098E0: (117, "library", "stl", "map<unsigned,unsigned> allocate18 and nullable409100 construction, catch409955.; map<unsigned,unsigned> allocate18 and nullable409100 construction, catch409955. Listing SHA256 a2c674beac8340af605bab34cb2fdcaa8973c8cc7aa8717d61317e39520ed684."),
            0x00409955: (21, "generated", "cleanup", "container allocation catch; Parent004098E0 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 5b59ca23f4d7545a3b6e093cb6ec4948b5f6f3a5dbfaaa1fdecd3355b7e4687c."),
            0x00409970: (138, "library", "stl", "map<string,SingletonInfo> sentinel allocation3C; map<string,SingletonInfo> sentinel allocation3C: nullable links0, color38=1,nil39=0, catch4099FA. Listing SHA256 f9ad8f86495bc39af9bc72c129b14c4ec92eef7e65be0c2044c72536616de2e2."),
            0x004099FA: (21, "generated", "cleanup", "container allocation catch; Parent00409970 saved allocation EBP-18 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 92a0371b9290988145e21dd0909b0f37020c824f97c81fc238ed7101bb183069."),
            0x00409A10: (117, "library", "stl", "map<string,SingletonInfo> allocate3C and nullable409340 construction, catch409A85.; map<string,SingletonInfo> allocate3C and nullable409340 construction, catch409A85. Listing SHA256 5f39099a7dcbc3826add3544b26b963a3b65143adb779c6549a15d2a0c16ceb9."),
            0x00409A85: (21, "generated", "cleanup", "container allocation catch; Parent00409A10 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 1f18c042cf4ef12fb5cbb4f32e09293edeaf33232a30c251971024c46abd3e5d."),
            0x00409AA0: (138, "library", "stl", "map<unsigned,string> sentinel allocation30; map<unsigned,string> sentinel allocation30: nullable three links0,color2C=1,nil2D=0, catch409B2A. Listing SHA256 87f97874883e41f520fa7abcf690f5a1bdb86c2e154f5b4aeb4ec3d8e70ff8fe."),
            0x00409B2A: (21, "generated", "cleanup", "container allocation catch; Parent00409AA0 saved allocation EBP-18 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 abedc6cdbbda7a38d1b5821cfddfb81488ec28c48a62d464d85996a6f477bc31."),
            0x00409B40: (56, "library", "stl", "map<unsigned,unsigned> recursive erase; map<unsigned,unsigned> recursive erase: nil15 stop, recurse right/save left/free then tail-walk left. Listing SHA256 764289330e4b305c6c9ef48d387f34ecdff776c153558991ab573028cf169f25."),
            0x00409B80: (19, "generated", "implicit-destructor", "ClassInfo implicit destructor; Only deep string member+8 destruction; other fields scalar/nonowning. Used by the vector algorithms. Listing SHA256 12aeb2c3a985604aa054241af4dc530d596df6847646f35c1d3fa8970dcd6b9f."),
            0x00409BA0: (110, "library", "stl", "uninitialized_copy<ClassInfo>; uninitialized_copy<ClassInfo>: stride28 allocator construction4093A0, SEH409C0E rollback, destination end return. Listing SHA256 5068353ad19582579080a940e821ae2ecab480ffed982d4b57f41746d1787edb."),
            0x00409C0E: (39, "generated", "cleanup", "container construction catch; uninitialized_copy<ClassInfo> rollback: destroy strings+8 in constructed destination stride28 then rethrow; parent409BA0. Listing SHA256 f85b10114f39d7b9210e86298dd0efc7d7d91d1d57184546a2c643bec5827f86."),
            0x00409EE0: (98, "library", "stl", "map<unsigned,string> find; map<unsigned,string> find: unsigned lower_bound then key<=input acceptance; nil2D; hidden iterator. Listing SHA256 a68e1b3f0b3f3398b6e5fb9c1dae8811dfae8355b9961e3b7ce6aaadd82fa6ec."),
            0x00409F50: (98, "library", "stl", "map<unsigned,unsigned> find; map<unsigned,unsigned> find: same unsigned descent/acceptance with nil15. Listing SHA256 c3c824e9707f5f7de99b61beec47c725126845dbc705efb0207126c453e42c89."),
            0x00409FC0: (85, "library", "stl", "map<string,SingletonInfo> find; map<string,SingletonInfo> find:406B90 lower_bound then imported !less(input,key); return head if miss. Listing SHA256 d1dc899bae98a6f81e51c08eedbe4f5ef8946f863a84b661fe9b0b894476553b."),
            0x0040A020: (85, "library", "stl", "map<string,pointer> find; map<string,pointer> find:406800 lower_bound then imported !less(input,key); iterator result. Listing SHA256 911050a6954e25646d53a72d09f0abd47aba5e1519a0964d93117e7745494c98."),
            0x0040A080: (380, "library", "stl", "map<unsigned,string> insert/rebalance; map<unsigned,string> insert/rebalance: limit07FFFFFD, allocate409490, attach root/extrema/child, mirrored red-black recolor/rotation using404D90/40CD80; root black. Listing SHA256 05fa25b7e9f65f5cfd0742f7cbb32f4c233305d2322943236259e48647ae770a."),
            0x0040A200: (380, "library", "stl", "map<string,pointer> insert/rebalance; map<string,pointer> insert/rebalance: limit07FFFFFD, allocate409520, same root/extrema/mirrored red-black restoration, color2C. Listing SHA256 7178f1426e161005c74036a92f360967139a380c3794be32a30d80c36dbd30eb."),
            0x0040A380: (380, "library", "stl", "map<unsigned,unsigned> insert/rebalance; map<unsigned,unsigned> insert/rebalance: limit1FFFFFFD, allocate4098E0, root/extrema, mirrored recolor/rotations408F50/409290, color14. Listing SHA256 684a578500cb33e45ecec77f24063c5394bd41a846ccb6f354f64f1068c15a29."),
            0x0040A500: (380, "library", "stl", "map<string,SingletonInfo> insert/rebalance; map<string,SingletonInfo> insert/rebalance: limit05D1745B, allocate409A10, root/extrema, mirrored recolor/rotations408E80/404F90, color38. Listing SHA256 9e54846712f2abe80397be6b71a1aeadcc8f4d5f5ab33a385de130bc1bda9c5b."),
            0x0040A680: (65, "library", "stl", "map<unsigned,string> recursive erase nil2D; map<unsigned,string> recursive erase nil2D: right recursion,left tail,keyed mapped string+10 destructor/free. Listing SHA256 687ba809384a26038ae9ebd8a505ae254a11bba8d176184486a0ad76cd47a3d3."),
            0x0040A6D0: (65, "library", "stl", "map<string,SingletonInfo> recursive erase nil39; map<string,SingletonInfo> recursive erase nil39: right recursion,left tail,key string+C destructor/free. Listing SHA256 dc91d95d8f5eb9c8afa847c9bf3f68041b1325515f6ca9e2d54d0eab2ab02610."),
            0x0040A720: (109, "library", "stl", "uninitialized_fill_n<ClassInfo>; uninitialized_fill_n<ClassInfo>: nullable allocator4093A0 repeated count, stride28, rollback40A78D. Listing SHA256 546c4d5a796ca585afcabe57cc0e2f8d16801cd69e929dfc9f0dc6aa03a87359."),
            0x0040A78D: (43, "generated", "cleanup", "container construction catch; uninitialized_fill<ClassInfo> rollback: constructed destination range string+8 destruction stride28 then rethrow; parent40A720. Listing SHA256 a1471dc4169bb7b80d40e068f13c79ee850d6539f6b34be317855ecff6ae3d16."),
            0x0040AB50: (181, "library", "stl", "map<unsigned,string> unique insert; map<unsigned,string> unique insert: unsigned descent, begin/predecessor duplicate check;40A080 if missing, iterator/bool result. Listing SHA256 21c683ebe6fdcf2c95021e1c794c7a34ec3897123a3a1c3c7b8991a50ebdfe18."),
            0x0040AC10: (205, "library", "stl", "map<string,pointer> unique insert; map<string,pointer> unique insert: imported lexical string< descent and predecessor duplicate test,40A200 insert or iterator,false. Listing SHA256 586acd37cfbf2a4b7f92f00df766530daffaa7890673e87820b0f32f0afb50db."),
            0x0040ACE0: (181, "library", "stl", "map<unsigned,unsigned> unique insert; map<unsigned,unsigned> unique insert: unsigned descent/predecessor,40A380 insert or duplicate iterator,false. Listing SHA256 fa7a084a0270757065b7b503f6bcd9babe19e19c341ff2f4ca5f3a15d3291601."),
            0x0040ADA0: (176, "library", "stl", "map<unsigned,unsigned> range erase; map<unsigned,unsigned> range erase: whole tree recursive409B40,self-linked sentinel,size0; partial successor before4095B0 erase; final iterator. Listing SHA256 054aea2b5d0cffb4e964a4d99c677c2196e7f66725d5a3d62ef45ab63cee3b21."),
            0x0040AE60: (205, "library", "stl", "map<string,SingletonInfo> unique insert; map<string,SingletonInfo> unique insert: string less descent/predecessor,40A500 insert or duplicate iterator,false. Listing SHA256 3d4f3af6b5dd7c8624483008989f8beaac1666bd9729ff99624d316fac50496c."),
            0x0040AF30: (65, "library", "stl", "map<string,pointer> recursive erase nil2D; map<string,pointer> recursive erase nil2D: recurse right,save left,destroy key+C/free,tail walk left. Listing SHA256 132ec51c07e30580670bd7f8ee0374720ff3c1a5a3a57c007c56c258b3eae833."),
            0x0040AF80: (27, "library", "stl", "uninitialized_copy<ClassInfo> forwarding wrapper409BA0 with three pointers, returns resulting destination.; uninitialized_copy<ClassInfo> forwarding wrapper409BA0 with three pointers, returns resulting destination. Listing SHA256 9074bfa3cafff54b284b4e8c0269238d7eac9d1c3ff51912b09716b44b64be2b."),
            0x0040B120: (341, "library", "stl", "map<unsigned,unsigned> hinted insert; map<unsigned,unsigned> hinted insert: empty/begin/end/interior adjacent key fast paths, fallback40ACE0 unique insert. Listing SHA256 253a1378fd2570a116220f778f38c3e70a865ff1ca5f21ecdfe961251a522840."),
            0x0040B280: (38, "library", "stl", "destroy<ClassInfo> range; destroy<ClassInfo> range: stride28, string+8 destructor only; pointer payload not owned. Listing SHA256 442e052d55028f34a3b1fb6e844e3e986a2d04a9b5299ec4d74440fd600ad850."),
            0x0040B2B0: (64, "library", "stl", "vector<ClassInfo> tidy; vector<ClassInfo> tidy: destroy stride28 string fields, deallocate nonnull buffer, zero all three pointers. Listing SHA256 2a9ae9325f2c91b033537103a0c27f840de66a4cf6a3cf150ebf19c85e4b24ca."),
            0x0040B2F0: (41, "library", "stl", "uninitialized_fill_n<ClassInfo> wrapper40A720; return begin+count*28.; uninitialized_fill_n<ClassInfo> wrapper40A720; return begin+count*28. Listing SHA256 53d66c7860aace0c01fb54bae683ce74f80419ae5d6b47f8ba5e3567dfafd42e."),
            0x0040B320: (415, "library", "stl", "map<string,SingletonInfo> hinted insert; map<string,SingletonInfo> hinted insert: empty/begin/end and neighbour comparisons, fallback40AE60; iterator result. Listing SHA256 da497ac31aabde157c104bd159494a15a1f61e069a16b6b867a3db895738d8a5."),
            0x0040B4F0: (176, "library", "stl", "map<unsigned,string> range erase; map<unsigned,string> range erase: whole40A680/tree reset or partial successor and40D6A0 erase; iterator result. Listing SHA256 c2f8aa5fd7653dc2284c3e64404955fcf6fd2aa8df7761484c5d2bc1fbcf56d1."),
            0x0040B5B0: (684, "library", "stl", "vector<ClassInfo> fill insert; vector<ClassInfo> fill insert: local value copy, checked max06666666, grow1.5x/minimum required; new-buffer prefix/fill/suffix with rollback40B773; or in-place long/short suffix shift/fill with rollback40B820; destroy local string. Listing SHA256 2d7772e5e2153a2bad52f19b05c01bae4693fd78c759e554708d514b8ac9d849."),
            0x0040B773: (34, "generated", "cleanup", "container construction catch; vector<ClassInfo> growth rollback:40B280 destroy constructed new range,40F6E0 deallocate, rethrow; parent40B5B0. Listing SHA256 2ea030fdb7b9ab9f27c3aadea422b6c3dbdf055a2b6f10df79912d54d355c7bb."),
            0x0040B820: (41, "generated", "cleanup", "container construction catch; vector<ClassInfo> in-place rollback:40B280 destroy suffix at insertion+count28 through saved end+count28, rethrow; parent40B5B0. Listing SHA256 379f9fb7c85513a93fef14104ef1c9eda8442384176e46eb66528593b28a775e."),
            0x0040B8B0: (176, "library", "stl", "map<string,SingletonInfo> range erase; map<string,SingletonInfo> range erase: whole40A6D0/tree reset or partial successor+405BD0 erase; iterator result. Listing SHA256 8f8c3fef9f4f17bcdda7f363d650ccdbd69e0d4b784ce6eb1f48dd91dcf62dbb."),
            0x0040B970: (113, "library", "stl", "map<unsigned,unsigned> operator[]; map<unsigned,unsigned> operator[]: lower_bound, return mapped reference on hit, else zero mapped pair/hinted insert40B120. Listing SHA256 15e29fc79caa562fe3ed971cde66fc5e3b3669effa09b31c85ac5ca3b9497929."),
            0x0040B9F0: (118, "library", "stl", "map<string,SingletonInfo> operator[]; map<string,SingletonInfo> operator[]: lower_bound406B90, hit returns+28, else default mapped local and40B320 hinted insert. Listing SHA256 af87f2181e102ff315713d4b4c17d679a93c3febe4349bcc748da9ff6e6f4946."),
            0x0040BA70: (105, "library", "stl", "vector<ClassInfo> single insert; vector<ClassInfo> single insert: save position index before40B5B0(count1), materialize iterator from relocated begin. Listing SHA256 1dada38158060a2e3a4160bc40d1505bd3cdd56089d47f95ab524d5f084db7e5."),
            0x0040BAE0: (176, "library", "stl", "map<string,pointer> range erase; map<string,pointer> range erase: whole40AF30/reset or partial successor+4053F0 erase; final iterator. Listing SHA256 0f38f84f1b40a3b5d04c49ef7b01cb188fc34397a3e4c1438209037dbe6c14e1."),
            0x0040BF80: (131, "library", "stl", "vector<ClassInfo> push_back; vector<ClassInfo> push_back: spare capacity allocator-fill count1/end+=28, else40BA70 at end. Listing SHA256 597e13809c801d50ce6029ce92343f8637bf5480f06fd7efb8102246b3750738."),
            0x0040CCC0: (34, "generated", "scalar-deleting-destructor", "EventNode scalar deleting destructor; Store base vptr424538, flags&1 conditionally deallocate40F6E0; return receiver RET4. Listing SHA256 225cce4501a02a4ea8574d9d17bf47ef04376b9d09acc7f34c1d06a5a24d81fb."),
            0x0040CDE0: (61, "library", "stl", "map<unsigned,string> node constructor; map<unsigned,string> node constructor: links0/4/8,unsigned key+C,deep string value+10,color2C,nil2D0. Listing SHA256 bd865599b71ec56e9c67503fc8863c14c8f2a519194934f2bc4b79d488c3b1ac."),
            0x0040CE20: (117, "library", "stl", "map<int,string> allocation30, nullable40CDE0 constructor; catch40CE95 frees/rethrows.; map<int,string> allocation30, nullable40CDE0 constructor; catch40CE95 frees/rethrows. Listing SHA256 85edda8572903233f5bff403a2b2929ba67c3b56f55cc21d73d221ac8b385851."),
            0x0040CE95: (21, "generated", "cleanup", "container allocation catch; Parent0040CE20 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 d0c647767d185346d27a426d848272f4a748eb3d268b6cc432be0be20b6b51b6."),
            0x0040CEB0: (138, "library", "stl", "map<int,string> sentinel allocation30, nullable zero links,color2C1,nil2D0; catch40CF3A.; map<int,string> sentinel allocation30, nullable zero links,color2C1,nil2D0; catch40CF3A. Listing SHA256 ccd4141389ef69cbdf727ae368c88e26b40a106ec45b36b8b6b5859064167f10."),
            0x0040CF3A: (21, "generated", "cleanup", "container allocation catch; Parent0040CEB0 saved allocation EBP-18 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 9876c8dd84682d37715ecab54317b48c35316dabd1a3b6ac3214dd1491c5d8c6."),
            0x0040CF50: (96, "library", "stl", "distance map iterators; distance map iterators: increment caller count until end, complete nil2D successor walk. Listing SHA256 666e7e39c278a1eb0dfb402cf07a71d889433fe07448084f20da2cb9df38a0da."),
            0x0040CFB0: (98, "library", "stl", "map<int,string> find; map<int,string> find: signed lower_bound and reverse comparison; hidden iterator or head. Listing SHA256 f7fc6ca2e40af06a6cadc55f32e6502dd08f99635908a14415779074f75bfa91."),
            0x0040D020: (90, "library", "stl", "map<int,string> equal_range; map<int,string> equal_range: signed upper/lower bound independent traversals, two-iterator result. Listing SHA256 292029e765243d6b46a3838fa87d22f24074132501265365c4ebeca101f146c2."),
            0x0040D080: (380, "library", "stl", "map<int,string> insert/rebalance; map<int,string> insert/rebalance: limit07FFFFFD,40CE20 allocate,root/extrema,mirror rotations/recolor and root black. Listing SHA256 d9fe60e1eb763c2cb1786d2790f0b5625d4962432ad600d6a867d571ec142cf1."),
            0x0040D5E0: (181, "library", "stl", "map<int,string> unique insert; map<int,string> unique insert: signed comparisons/descent, predecessor duplicate check,40D080 or existing,false. Listing SHA256 2710a67dac9443d7f51f1d7f147e5e67d8a0b6b6c746dc2e28f106b626168552."),
            0x0040D6A0: (657, "library", "stl", "map<unsigned,string> erase; map<unsigned,string> erase: nil2D invalid iterator throws; successor/splice/root/extrema; mirrored sibling fixup404D90/40CD80; mapped string+10 destroy/free; nonzero size--; successor output. Listing SHA256 2add4553b0c03902118544a1082de799e9e6d861f7a6f82b89271d412c082c97."),
            0x0040D940: (65, "library", "stl", "map<int,string> recursive erase; map<int,string> recursive erase: nil2D stop; recurse right,left tail,string+10 destroy/free. Listing SHA256 2dcde91396c536e2c236f17f3622cc15887f5e151a4effd78ff413567b169492."),
            0x0040DAE0: (176, "library", "stl", "map<int,string> range erase; map<int,string> range erase: whole40D940/reset or partial increment+40D6A0; final iterator. Listing SHA256 f6658ea39497ffc3af9ccbb46cc501a777aa78d71e254b759504811a389d3acd."),
            0x0040DBA0: (78, "library", "stl", "map<int,string> erase key; map<int,string> erase key:40D020 equal_range, distance40CF50,40DAE0 erase range, return removed count. Listing SHA256 b31c0e90f26f7f237afa9b5689127c64540dab9f9ce4dc776b2234d7efa8071b."),
            0x0040DF10: (111, "library", "stl", "DllStlAllocator list<pointer> sentinel allocateC via40ED10; nullable self next/prev; catch40DF7F.; DllStlAllocator list<pointer> sentinel allocateC via40ED10; nullable self next/prev; catch40DF7F. Listing SHA256 c417b56bf7f00bcc0a8b6590f9ab5ff0f82e0724dcee040c881b677cf48fca52."),
            0x0040DF7F: (17, "generated", "cleanup", "container allocation catch; Parent0040DF10 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 338f0b6e71147a4828583fa5ae28ea6c8a197d04c7dd87aaa4f6e95a4f3da5e3."),
            0x0040DFA0: (105, "library", "stl", "DllStlAllocator list<pointer> node allocateC; nullable next/prev/payload copies, catch40E009.; DllStlAllocator list<pointer> node allocateC; nullable next/prev/payload copies, catch40E009. Listing SHA256 a0eabb38ebd4f87641f1317475e66c15c06b8c7293997da3f80f0db186dc7258."),
            0x0040E009: (17, "generated", "cleanup", "container allocation catch; Parent0040DFA0 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 5f06b29567ebf53fa13513923b1b2be34054aa83e32afe55ba6418642a048298."),
            0x0040E020: (65, "library", "stl", "map<string,pointer> node constructor; map<string,pointer> node constructor: links0/4/8,deep string key+C,payload word28,color2C,nil2D0. Listing SHA256 2374f0ad6933d55f7dd1213718d0bb0d7934995c0b108a6315760d077d081b1f."),
            0x0040E190: (138, "library", "stl", "NoCase multimap<string,pointer> sentinel allocation30, nullable zero links,color2C1,nil2D0; catch40E21A.; NoCase multimap<string,pointer> sentinel allocation30, nullable zero links,color2C1,nil2D0; catch40E21A. Listing SHA256 b567b511ad0f34eeb765d58d1007af93150414e77500d3aba3f0d6f03a464dea."),
            0x0040E21A: (21, "generated", "cleanup", "container allocation catch; Parent0040E190 saved allocation EBP-18 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 d6f410d63d2f177cbcb0d4ed39bba5cb2e076de67a5b969611551876ac54e7f4."),
            0x0040E230: (117, "library", "stl", "NoCase multimap<string,pointer> node allocate30,nullable40E020 construction; catch40E2A5.; NoCase multimap<string,pointer> node allocate30,nullable40E020 construction; catch40E2A5. Listing SHA256 1b2588cff712b14959cb5aab07c49ce6df57d5da77b6359d458ffe63adf55cbd."),
            0x0040E2A5: (21, "generated", "cleanup", "container allocation catch; Parent0040E230 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 1efc016c5bedaf5e5d969c9efc0ebf084e6500fe6a6c2bef0c719ad41a1c425d."),
            0x0040E2C0: (380, "library", "stl", "NoCase multimap insert/rebalance; NoCase multimap insert/rebalance: limit07FFFFFD,40E230 allocate,attach root/extrema,mirrored rotations/recolor40460C/404895,color2C. Listing SHA256 b7ed84ebd4edf142f5dbad7218bc24be277d230dbbf0b5d8c545bedda0e1c448."),
            0x0040E690: (141, "library", "stl", "NoCase multimap insert; NoCase multimap insert: _stricmp descent (<0 left,else right), always40E2C0 insert, iterator,true. Listing SHA256 c25ae698b9e9efae4b98fab16266a63a6e0402abb01f099292bc092013f35eff."),
            0x0040ECE0: (46, "generated", "scalar-deleting-destructor", "Thread scalar deleting destructor; Call40EB70, flags&1 delete40F6E0, return receiver RET4. Listing SHA256 faa8398cb4c2e443a0ca3c4c8107421a224a135a29e4b405cc7b491a381fcd26."),
            0x0040F640: (64, "generated", "scalar-deleting-destructor", "Win32 system info scalar deleting destructor; Inlined40F210 effects: psapi conditional FreeLibrary, string/base destruction; flags&1 free, receiver result RET4. Missing concrete class does not make this compiler delete wrapper an engine body. Listing SHA256 4fdf35e5a71e5e696a5dcbcaf20502b602a24e63a4056c562fe277fd1e3e3c1b."),
            0x0040F730: (34, "generated", "scalar-deleting-destructor", "Console scalar deleting destructor; Base vptr424940; flags&1 free40F6E0; receiver RET4. Listing SHA256 1765f2c31a14fc246b3ba8c999ff4567c39b52aa11023e5aadd444119b497e3f."),
            0x0040FACF: (17, "generated", "cleanup", "container allocation catch; Parent0040FA60 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 120c3f44894ad595ce3e091e1bfd150718a3835fbb3f399d35951a66394251ee."),
            0x0040FC29: (17, "generated", "cleanup", "container allocation catch; Parent0040FBC0 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 55ce162a3c9f87ce196b4909a423241983a2ebfcaa37a3bc58e561e5039b62f1."),
            0x0040FF1F: (21, "generated", "cleanup", "container allocation catch; Parent0040FEB0 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 84de5d99315023c28ee54ba93b1e2c57442295b3798cb83fff90b3788a923ac3."),
            0x0040FFAD: (21, "generated", "cleanup", "container allocation catch; Parent0040FF40 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 57814c92667de007da4febb1327cf2ad9ea8d736258ca2dddebab07679a7be0c."),
            0x004100B5: (21, "generated", "cleanup", "container allocation catch; Parent00410040 saved allocation EBP-14 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 ee77c60c7731992fc63b29022c84d2a58d4ef1f0dcbbdd6a1ea5f997564f7b07."),
            0x004101CA: (21, "generated", "cleanup", "container allocation catch; Parent00410140 saved allocation EBP-18 freed then _CxxThrowException(0,0); whole catch instructions checked. Listing SHA256 aff53457b70ba70f30506c624f28a12b0684b9793cf38f64f3252ffc5261d3d3."),
            0x0041E920: (138, "library", "stl", "map sentinel allocation 30; Allocate 30, nullable link stores0, color(size-4)=1,nil(size-3)=0; SEH saved allocation cleanup; standalone counterpart of the DLL allocator pattern, not paired by shape alone. Listing SHA256 f4a145da31d8826be30a25bb7e93b426d22edfdf10789343756e06c45ba24d8b."),
            0x0041E9AA: (21, "generated", "cleanup", "map allocation catch; Parent0041E920; free saved allocation EBP-18 then _CxxThrowException(0,0). Listing SHA256 8973d8f00a7a0253ea111042120223817fbc61a76bb0bbbacafedf4b6ed96e67."),
            0x0041E9C0: (138, "library", "stl", "map sentinel allocation 24; Allocate 24, nullable link stores0, color(size-4)=1,nil(size-3)=0; SEH saved allocation cleanup; standalone counterpart of the DLL allocator pattern, not paired by shape alone. Listing SHA256 9a14c534b6839b546a9f4ea89c72ff45dfb1838f56609a3ba3f8b04e281ed094."),
            0x0041EA4A: (21, "generated", "cleanup", "map allocation catch; Parent0041E9C0; free saved allocation EBP-18 then _CxxThrowException(0,0). Listing SHA256 954e1765da0275433a8f93784ed86352dbc379423258f6bcf6da6ceac5e1f959."),
            0x0041EA60: (113, "library", "stl", "NoCase map find; Exact whole-instruction pair to BF2VoipServer.dll:0x1001F250; 49 instructions, template SHA256118ae7ae50a95611d99c28493321560e073f5ac78f1d8cca368da13b2257f3d8; substitutions 0x1000ce90=0x0041e8b0;0x1001f278=0x0041ea88;0x1001f27b=0x0041ea8b;0x1001f285=0x0041ea95;0x1001f288=0x0041ea98;0x1001f2a9=0x0041eab9;0x10022190=0x0042320c. Imported decorated names, full literals, globals and call targets checked in binding-pair-proof.json and current listing template rechecked. Transferred decision: lower_bound1000CE90; compare input against node key using _stricmp; accept candidate >=0, else end; iterator output. Listing SHA256 3b569d986b2f4584c1995aaa3abb8763c3571287b891089751a24172b156bf4a. Listing SHA256 884043e7aa2b07ae24b71f4054d333f756c61afc5330bbf550f5b51e482b1392."),
            0x0041EBC0: (138, "library", "stl", "map sentinel allocation 2C; Allocate 2C, nullable link stores0, color(size-4)=1,nil(size-3)=0; SEH saved allocation cleanup; standalone counterpart of the DLL allocator pattern, not paired by shape alone. Listing SHA256 a1eeb994630f14cedc5217182b9df3a42813d3aaa04f0fc10dcb3249b582a686."),
            0x0041EC4A: (21, "generated", "cleanup", "map allocation catch; Parent0041EBC0; free saved allocation EBP-18 then _CxxThrowException(0,0). Listing SHA256 7b6789c8a2225eb7a6eda813ddbc58a18553ef212ec4655985b472be0dbded1c."),
            0x0041EC60: (138, "library", "stl", "map sentinel allocation 20; Allocate 20, nullable link stores0, color(size-4)=1,nil(size-3)=0; SEH saved allocation cleanup; standalone counterpart of the DLL allocator pattern, not paired by shape alone. Listing SHA256 310ee6e915437226c417047a9b2177c5a13e4d13d9ef5b7a7277cc9dc5cb910b."),
            0x0041ECEA: (21, "generated", "cleanup", "map allocation catch; Parent0041EC60; free saved allocation EBP-18 then _CxxThrowException(0,0). Listing SHA256 66ace1c8ea3c2c98856a8544dca2bbb7fd45b8c4eb830f704f4b87f4911c9cf4."),
            0x00420E94: (31, "library", "crt", "_EH_prolog; Push -1/EAX handler; install FS:[0] record, save EBP and set frame; no engine code. Listing SHA256 3e1199b5082b47b27b05f53e9fac2472a2135e67ae615ee758fb9e9bb28704c0."),
            0x00421164: (117, "library", "crt", "_ftol2; Read x87 ST0, FISTP64 under current CW then residual/sign correction to truncate; EDX:EAX return. MSVC helper, not a console expression function. Listing SHA256 a7589f7aa62d81b2ff503af12acb23ee2932e1eb162611230343ea9c0afc89ea."),
            0x00421353: (24, "generated", "cleanup", "vector constructor iterator unwind; Parent CRT constructor iterator4212FB, saved flag EBP-1C, optional __ArrayUnwind then RET; no application operations. Listing SHA256 3b65eaf56d791b69823aa3123589d7d4768614f3b163cd17d7386f21b6d775da."),
            0x00421488: (61, "library", "crt", "CRT global terminator walk; SEH prolog, table interval428B90..428B90 (empty here), invoke nonnull terminators then epilog. CRT startup support. Listing SHA256 8c5b97659293aac920a78a7f8824f443cda270db31e02ea621e3c25be1b25b06."),
            0x00422620: (10, "generated", "atexit-destructor", "Win32 system info static exit callback; Constant this42ECA8 then tail JMP40F210; exact static destructor registration40F133 passes422620 to atexit. Does not claim a recovered concrete class. Listing SHA256 3a7b156cf13382e0ceb3eb77a08171f68af944a61ab00f4062307b61dd484adc."),
            0x004093E0: (24, "library", "stl", "allocator<string>::construct; Nullable destination test; imported string copy construction with caller argument; RET8; same operation as DLL10004C00 with constructor forwarding inlined. Listing SHA256 96ebc9f7190d32968e632c928d6cf6a217c3a742ec8c636b7d43b8f28cbcae3b."),
            0x00409C40: (110, "library", "stl", "string uninitialized copy; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000C730: 39 instructions, template SHA256bf6c9bbbe7573b33d99dde68feab9b18e65435eafe5c61330fa2be41be19e5ac; owner callee of 1000C860/0040AFA0; callee of 1000C920/0040BBA0; substitutions 0x10004c00=0x004093e0;0x1000c766=0x00409c76;0x1000c782=0x00409c92;0x100201d0=0x421b00. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: EH frame; placement string copy10004C00 while first!=last, source/destination stride28; return destination, catch destroys prefix. Listing SHA256 83f24c71aa8270e8be0a48c76ded35fd57077a7f86b35b0e3b93ee53622fc810."),
            0x0040A7C0: (109, "library", "stl", "string uninitialized fill; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000C7D0: 39 instructions, template SHA25600f93a4abafcee7b1156c354be19614bffd729eadcbc8bf9d48ab84f558cab90; owner callee of 1000C8F0/0040B4C0; callee of 1000CCB0/0040C7D0; substitutions 0x10004c00=0x004093e0;0x1000c805=0x0040a7f5;0x1000c823=0x0040a813;0x100201e0=0x421b20. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: EH frame; count-controlled placement copies from one string, stride28, zero count no construction; catch destroys prefix. Listing SHA256 a1949fefc8c6d32e7a89e22286cdefc7434abd0b396392c0a38d7c5d995dd439."),
            0x0040AFA0: (27, "library", "stl", "string uninitialized copy wrapper; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000C860: 12 instructions, template SHA2560f0fd1b70e6d4c722fcce1bafe5e0287ceee1887e553b3ce74f6c6eb6c2e8e8a; owner callee of 1000C920/0040BBA0; substitutions 0x1000c730=0x00409c40. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Marshal first/last/destination plus allocator argument into1000C730; RET12, no authored operation. Listing SHA256 b22167f75669d06ed61452d475a6569ae698d89b14e32f16a600d410bea2648f."),
            0x0040B4C0: (47, "library", "stl", "string uninitialized fill wrapper; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000C8F0: 21 instructions, template SHA25692a18c8ae1d4cf3dfba26fcb7916a15ee2391110c223e65a067d9b52d403baff; owner callee of 1000C920/0040BBA0; substitutions 0x1000c7d0=0x0040a7c0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Marshal count/value/destination to1000C7D0 and return destination+count*28, RET12. Listing SHA256 177bc4558400f7a8a8c116e9605c80f0b59652a6cc2d3c6df439806d30308eba."),
            0x0040BBA0: (703, "library", "stl", "vector<string> fill insert; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000C920: 260 instructions, template SHA256bb437b8d89995e60b333af7c7c4c1e4f50cfc77d291ce1bbd2ccb823c757add6; owner callee of 1000CC30/0040C010; substitutions 0x1000a030=0x0040f6a0;0x1000a070=0x0040f6e0;0x1000c640=0x004021a0;0x1000c670=0x004021d0;0x1000c6c0=0x00409180;0x1000c6f0=0x00409250;0x1000c730=0x00409c40;0x1000c860=0x0040afa0;0x1000c880=0x00402e20;0x1000c8f0=0x0040b4c0;0x1000c95e=0x0040bbde;0x1000c976=0x0040bbf6;0x1000c989=0x0040bc09;0x1000c9a2=0x0040bc22;0x1000c9b4=0x0040bc34;0x1000c9be=0x0040bc3e;0x1000c9d7=0x0040bc57;0x1000c9f4=0x0040bc74;0x1000c9f6=0x0040bc76;0x1000ca00=0x0040bc80;0x1000ca19=0x0040bc99;0x1000ca2a=0x0040bcaa;0x1000ca92=0x0040bd12;0x1000caaa=0x0040bd2a;0x1000cac8=0x0040bd48;0x1000cb0c=0x0040bd8c;0x1000cbd1=0x0040be51;0x1000cc0b=0x0040be8b;0x1000cc12=0x0040be92;0x100201f0=0x421b40;0x10022064=0x004230e8;0x10022068=0x004230ec. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Count overflow/length_error; in-place spare capacity splits tail>count vs tail<=count, copy backward/fill; reallocation grows max(1.5*old,new), uninitialized-copy/fill/copy, destroys old range then installs pointer triple. Both EH catches destroy new prefix/free and rethrow. Listing SHA256 102e3cd0ba650961f7e21676ccad58cb5a118466db31d0a72080d041adf757bc."),
            0x0040C010: (115, "library", "stl", "vector<string> insert single; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000CC30: 49 instructions, template SHA2567b03341ee2c50ac64099d2d7e5c0085f3cf31ebc84763953d34da66c9b31205c; owner callee of 1000CCB0/0040C7D0; substitutions 0x1000c920=0x0040bba0;0x1000cc5f=0x0040c03f;0x1000cc63=0x0040c043;0x1000cc7a=0x0040c05a. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Save insertion offset/28 before reallocating fill insert(count1), rebase output iterator on new first; RET12. Listing SHA256 f1ce290d0cf60347d966ad2113ac7cf18bc7162160f4e5bddfee64ad1d9a1354."),
            0x0040C7D0: (138, "library", "stl", "vector<string> push_back; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000CCB0: 62 instructions, template SHA2564529bafef680a4020ea73e28a0522a1f2cac00dcd0afd27ac52ada1e11bba15e; owner callee of 1001AF90/00414E70; callee of 1001BF70/00415E50; callee of 1001C060/00415F40; substitutions 0x1000c7d0=0x0040a7c0;0x1000cc30=0x0040c010;0x1000ccc3=0x0040c7e3;0x1000ccdb=0x0040c7fb;0x1000cd20=0x0040c840. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: If size<capacity construct1 at last and advance28; otherwise insert one at end through1000CC30; RET4. Listing SHA256 b4c771c73a0849f6d078e5b62a5586a1b9bc47430cf285234ebc04736bffe77d."),
            0x0040CCA0: (25, "library", "stl", "map maximum nil2D; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10015470, 10 instructions; template SHA256b53a8cf22429e7ce4186f7aff48b3f3dbc9327d9424e1f136f017d1619dc31af; substitutions 0x10015480=0x0040ccb0;0x1001548b=0x0040ccbb. Transferred decision: map maximum nil2D: follow right8 until child nil2D, return previous. Listing SHA256 dd158f331e3390a6622577b290282f957a3527b929b55c0de3339bf27a1b9a4d. Listing SHA256 ce9e42a4b3655cd75236917f50cedc2ac32a18760bca3b95adf922b7a7cbc3ef."),
            0x0040CD80: (87, "library", "stl", "map right rotation; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10015490, 35 instructions; template SHA256f3de8a17d9bb5983d7e5d08d9fc7a183a8ee2e8775aab48b8f60a8451dfa7dc8; substitutions 0x100154aa=0x0040cd9a;0x100154c6=0x0040cdb6;0x100154db=0x0040cdcb. Transferred decision: Move left pivot up, reparent right subtree when nonnil; root/parent link repair, pivot.right=old and old.parent=pivot. nil2D for10015490, nil45 for10015710; previously reviewed exact per-body table retained. Listing SHA256 5bad3b4804d66fab8e9b099af9fd695b0d6546a193b9824f67cae391ee6e84df. Listing SHA256 648c582e3be72cb8ffb9e63edf6dc351024e67c960264028a8af202dc0ac0900."),
            0x0040F900: (70, "library", "stl", "deque length_error throw; Construct literal deque<T> too long, exception/logic_error/length_error table423850; ThrowInfo428DC8 to _CxxThrowException; nonreturn, no engine policy. Listing SHA256 bf495378b77a530b1b562526e5378f7534e954f3db849e9c75c690a045ac3c3c."),
            0x0040F950: (37, "library", "stl", "list<string> node constructor; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x100153C0, 16 instructions; template SHA256ef35c47d1cae360c05e1c6f821e671e22999984a7b7497bef94a26e9404b1538; substitutions 0x10022064=0x004230e8. Transferred decision: list<string> node constructor: next/prev then copy string+8; receiver RET12. Listing SHA256 6184585afcadab997efac5b4870c6946bdb3a65630fa6e0bf44136871d0f37d8. Listing SHA256 efb39411fad6f2657fc24de618eaa6efdd2ac5ebc10fa1d6c2ed65e66838db04."),
            0x0040F980: (25, "library", "stl", "map maximum nil45; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x100153F0, 10 instructions; template SHA2562cc81af6cc14e3fdf0c68970943840abe02e211f7d8057207d1a6f07f291ba69; substitutions 0x10015400=0x0040f990;0x1001540b=0x0040f99b. Transferred decision: map maximum nil45: follow right8 until child nil45, return previous. Listing SHA256 c14944d1350a6b07bea8dc0d91529154afd3d9ab7218c22a2e94e3ff8307d327. Listing SHA256 85593016506154ff8d60a46da63b6bd26bdf8e473eb33f644a631839d7ea2312."),
            0x0040FA60: (111, "library", "stl", "DllStlAllocator list<pointer> sentinel; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x100155B0: 37 instructions, template SHA256e0fc80a2fa6ffc4ab42f4c9876c3c67e263cff927a08ee4f91ee2c86c9bd8d3b; owner callee of 1001AF90/00414E70; substitutions 0x1000d2c0=0x0040ed10;0x100155f1=0x0040faa1;0x10015607=0x0040fab7;0x10020230=0x421bb0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: DllStlAllocator list<pointer> sentinel: allocate12, null-aware self links0/4; catch1001561F. Listing SHA256 6896fd463c5e0354f9e597a2c13951e36539c604a96ab7dcf1c6a473e74be49d. Listing SHA256 daa4eb338806df1c43c74544ef1781ec12e08b69a312929afd81f07f8a2a631c."),
            0x0040FAF0: (103, "library", "stl", "NoCase map lower_bound nil45; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10015640, 43 instructions; template SHA2563b0bf8af5f6dbf0d1710dcde781feae29c3bfbb06c34b6b98062636855d9f7b0; substitutions 0x10015660=0x0040fb10;0x10015671=0x0040fb21;0x10015673=0x0040fb23;0x1001567d=0x0040fb2d;0x10015680=0x0040fb30;0x10015694=0x0040fb44;0x10015698=0x0040fb48;0x1001569f=0x0040fb4f;0x10022190=0x0042320c. Transferred decision: NoCase map lower_bound nil45: _stricmp(node.key,input)<0 goes right else save and left; result head when absent. Listing SHA256 d7e57f5c8c67844daa131949d26fdb94f527d21a8b63a15f31b636754c7951b6. Listing SHA256 ef45bdbc714f65efef8ee068049978074ed1968bf2fc146a394036dc8f528656."),
            0x0040FB60: (87, "library", "stl", "map right rotation; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10015710, 35 instructions; template SHA256135c7f9fb67a3ae327dbc849a454a066daa23275ba0665a98459412ec624339a; substitutions 0x1001572a=0x0040fb7a;0x10015746=0x0040fb96;0x1001575b=0x0040fbab. Transferred decision: Move left pivot up, reparent right subtree when nonnil; root/parent link repair, pivot.right=old and old.parent=pivot. nil2D for10015490, nil45 for10015710; previously reviewed exact per-body table retained. Listing SHA256 9e9239c98ab337a5561efc10e8e538c1f2441def367eaa7d976b922339caf3e5. Listing SHA256 9bc5f8b73068a417352b1dcd4066d86d0b0fda35f7eeb6e6ff641a35b9f50e9f."),
            0x0040FBC0: (105, "library", "stl", "DllStlAllocator list<pointer> node allocation12; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x100157C0: 35 instructions, template SHA25667fdcf7f3da8752423d594bdb8566094774392900f12876ea88ad9f4a2359fe2; owner callee of 100175C0/00411850; substitutions 0x1000d2c0=0x0040ed10;0x1001580f=0x0040fc0f;0x10020240=0x421bc0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: DllStlAllocator list<pointer> node allocation12: previous/next/pointer copied, catch10015829 frees/rethrows. Listing SHA256 217604806d559663bd12e26d486d0bbb30a53b29000f3f7215c6468e23dcd2cb. Listing SHA256 fb6218db10b94f9ceaf1b3e88c49c9db61195afe10fddcf1a150aad90dabbd4d."),
            0x0040FC40: (72, "library", "stl", "map<string,string> node constructor; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x100158F0, 30 instructions; template SHA2568651c28e7f563414fc9cd2758767c4875880ffd63987754cd8bf868fd2fada14; substitutions 0x10022064=0x004230e8. Transferred decision: map<string,string> node constructor: links0/4/8, deep key+C/value28; color44 input, nil45 zero; receiver RET20. Listing SHA256 48f7763826c07caa8ed2856a757e8826f46882c66ca943d426194f047f246d9b. Listing SHA256 76e2fad21ee1554fa4396adeda503cbd462c0a497c1b40119ac6b86c74e04d26."),
            0x0040FE80: (38, "library", "stl", "deque<string> subscript; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10015B30, 16 instructions; template SHA2564809c1bb00f0442b20c6343d26d54427f3906cb5c53e9dc3664b00a2b1cb5359; substitutions 0x10015b4c=0x0040fe9c. Transferred decision: deque<string> subscript: offset+index, unsigned wrap once by map size; return allocated element pointer; no bounds check. Listing SHA256 aece35feebb28231c6645cb3a962f41a342c1ed6aeb467ab9e4ad284a6e42a5e. Listing SHA256 216a716397d41d8d4820eef8ad3db1820432c8e5a9460c962ea4531bc9be975a."),
            0x0040FEB0: (111, "library", "stl", "list<string> sentinel; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10015B60: 38 instructions, template SHA256bad86942e07a578cc15796f106e77b2c7791f78099c6173ec939a35b33691b2d; owner callee of 1001C110/00415FF0; callee of 1001C1A0/00416080; substitutions 0x1000a030=0x0040f6a0;0x10015ba1=0x0040fef1;0x10015bb7=0x0040ff07;0x10020250=0x421bd0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<string> sentinel: allocate24, null-aware self links0/4; catch10015BCF. Listing SHA256 d66649789814a5a7d8a16c4d9c266b5a69a5cd31d2ba741f08d404a438fcb379. Listing SHA256 b00f3f273d295076cd4dcba557f96c93539388ad686fb5eb4900244d55a1853f."),
            0x0040FF40: (109, "library", "stl", "list<string> node allocate24, nullable153C0 link/string construction; catch10015C5D.; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10015BF0: 39 instructions, template SHA256c191d9a5eedfaa358f14fd4aef26c2aae6d07c9925dd47ea511f00b8e8ddb063; owner callee of 10016070/00410360; callee of 10017420/00411650; callee of 1001C1A0/00416080; substitutions 0x1000a030=0x0040f6a0;0x100153c0=0x0040f950;0x10015c41=0x0040ff91;0x10020260=0x421be0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<string> node allocate24, nullable153C0 link/string construction; catch10015C5D. Listing SHA256 b44fdafd26ec8875ae83cf1eb8ee38c80a62f5841d7dac1c1ba9b99edff9ae09. Listing SHA256 f55b4c75ebf0bcee59dccba49940546fa68e95b3eeec53fa1e3c480b4ad5ca30."),
            0x0040FFD0: (100, "library", "stl", "list<string> checked size increment; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10015C80: 31 instructions, template SHA256a04fbdef41daccaaba94cbbc0aa090682c800cfcae796f4118fa32988823e22b; owner callee of 10016070/00410360; callee of 10017420/00411650; substitutions 0x10015cd9=0x00410029;0x1001f402=0x00420e08;0x10022064=0x004230e8;0x10022074=0x004230f0;0x1002219c=0x00423218;0x10022290=0x423848;0x10022298=0x423850;0x100237ac=0x423940;0x10027edc=0x428dc8. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<string> checked size increment: 09249249-size <count throws list<T> too long, else add. Listing SHA256 9a284bc1b7ad53e476bd6ae934f418e92207716c3261dbef4c4dd33e20247604. Listing SHA256 b1218c3bb0637fbe87e4bebc98409db3796dda4499f6e92d3ad96dae72c54b08."),
            0x00410040: (117, "library", "stl", "map<string,string> node allocate48, nullable158F0 deep copy with links/color; catch10015D65.; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10015CF0: 43 instructions, template SHA2566d00fdadfca45ce77d6acba9d3b9f81b50f95891a3c31cc1cf1e105eaee1567f; owner callee of 100160B0/00410580; substitutions 0x1000a030=0x0040f6a0;0x100158f0=0x0040fc40;0x10015d49=0x00410099;0x10020270=0x421bf0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: map<string,string> node allocate48, nullable158F0 deep copy with links/color; catch10015D65. Listing SHA256 02224b9979fc799f3037b706b2d36735c02518d8c53207ee3a27a35afbf7946b. Listing SHA256 4ef663588981781a52a856ec18192d3f2ca4eebca192bf8b9804a23dc829871c."),
            0x004100D0: (100, "library", "stl", "list<pointer> checked size increment; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10015D80: 31 instructions, template SHA256460e9a2181df50e0269a7003717ce40554ca8cc6b2e5aa16f2a458282cf6dc2f; owner callee of 100175C0/00411850; substitutions 0x10015dd9=0x00410129;0x1001f402=0x00420e08;0x10022064=0x004230e8;0x10022074=0x004230f0;0x1002219c=0x00423218;0x10022290=0x423848;0x10022298=0x423850;0x100237ac=0x423940;0x10027edc=0x428dc8. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<pointer> checked size increment: 3FFFFFFF-size<count throws list<T> too long, else add. Listing SHA256 012c5071c76325c03149533553772903511c009c0eb20f4774ab34411bfbdb78. Listing SHA256 94d3a4143e5aa2e1354ab92127218b38c80ff131215e9aee901f2424f855c59f."),
            0x00410140: (138, "library", "stl", "map sentinel allocate48; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10015DF0: 49 instructions, template SHA2565f0e8cb06eed8537cfe7c656d56a56e2dc5420f7c5ecf3dea8dd59e3b13bad6f; owner callee of 1001C110/00415FF0; callee of 1001C580/00416460; substitutions 0x1000a030=0x0040f6a0;0x10015e2f=0x0041017f;0x10015e46=0x00410196;0x10015e5c=0x004101ac;0x10020280=0x421c00. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: map sentinel allocate48: nullable link construction, color44=1, nil45=0; catch10015E7A. Listing SHA256 1c141cfd161318bd2216fa98633cecf67f60d9aba02ad557f8a442f5cea9a8b6. Listing SHA256 2f9ad11ed654d4fa531f7252741e180ba69b052178ddf4d3402f7427567fdbb7."),
            0x004102E0: (113, "library", "stl", "NoCase map find; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10015FF0, 49 instructions; template SHA256118ae7ae50a95611d99c28493321560e073f5ac78f1d8cca368da13b2257f3d8; substitutions 0x10015640=0x0040faf0;0x10016018=0x00410308;0x1001601b=0x0041030b;0x10016025=0x00410315;0x10016028=0x00410318;0x10016049=0x00410339;0x10022190=0x0042320c. Transferred decision: NoCase map find: lower_bound15640, head test, _stricmp(input,node.key)>=0 accepts candidate; else head; hidden iterator. Listing SHA256 5504c56525246d71ac320c94a4a4f2be276795dfb07850a6c9edd7dd8bd05280. Listing SHA256 bcfe8e56dc79c3925d4e5292affa609c63d52a22e93cc27b86f63f25e7640bbc."),
            0x00410360: (53, "library", "stl", "list<string> insert before position; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10016070: 26 instructions, template SHA256555ede793549ebb517fc72c962b56a822dd86d13696c258adfe28643925c3b6d; owner callee of 10017660/004118F0; substitutions 0x10015bf0=0x0040ff40;0x10015c80=0x0040ffd0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<string> insert before position: create15BF0, checked size+1, position.prev and oldprev.next repaired. Listing SHA256 9c7a0b14a127c358dd60c5feddc0cd2cf27a2d08bdd171de47d49d52340a366e. Listing SHA256 b4ba658d091c324405b2063c647a62293f40b9a536feba5838768a10b3eb7662."),
            0x004103A0: (324, "library", "stl", "deque<string> grow map; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10004DE0: 133 instructions, template SHA256b07e5bc450bc607aed5129ce8df67c479ef81d8a1df9ed6babae1b0bedab3773; owner callee of 10017700/00411990; substitutions 0x10004b20=0x0040f900;0x10004e02=0x004103c2;0x10004e10=0x004103d0;0x10004e24=0x004103e4;0x10004eac=0x0041046c;0x10004eb8=0x00410478;0x10004efb=0x004104bb;0x10004f02=0x004104c2;0x10004f13=0x004104d3;0x1000a030=0x0040f6a0;0x1000a070=0x0040f6e0;0x100221b8=0x00423238. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: deque<string> grow map; 1.5x or minimum 8 growth, max_size 0x9249249, wrapped pointer copies and zero-filled unused slots Listing SHA256 32a73a94ec7ceee072f4f4304aebc7b46c6224a63bb6d4a6ad5072e1e680311c."),
            0x00410580: (380, "library", "stl", "map insert/rebalance; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x100160B0: 133 instructions, template SHA2563bdb1b25c53237d767d6059c36da36bbbc759106495cd58240bd5bf56dbae1a0; owner callee of 100174A0/00411730; substitutions 0x100156b0=0x00404e10;0x10015710=0x0040fb60;0x10015cf0=0x00410040;0x10016103=0x004105d3;0x10016139=0x00410609;0x1001614c=0x0041061c;0x1001615a=0x0041062a;0x10016170=0x00410640;0x10016184=0x00410654;0x1001619e=0x0041066e;0x100161ad=0x0041067d;0x100161ce=0x0041069e;0x100161e2=0x004106b2;0x10016201=0x004106d1;0x10016215=0x004106e5;0x1001f402=0x00420e08;0x10022064=0x004230e8;0x10022074=0x004230f0;0x1002219c=0x00423218;0x10022290=0x423848;0x10022298=0x423850;0x1002310c=0x4241d4;0x10027edc=0x428dc8. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: map insert/rebalance: unsigned size>04924922 throws; allocate string/string48; attach root/left/right with extrema; mirrored red/black parent/uncle recolor and rotations; root black; hidden iterator. Listing SHA256 058a2d398117f1e8dd7156ddc69268467f3e059d87c348cf26dc05a334eed8f5. Listing SHA256 8119dab94cce833ffc6e767cb388c9e697dd5b5887440e0c0abe155fd7bdc27a."),
            0x00410700: (67, "library", "stl", "list<string> erase; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x100164D0, 29 instructions; template SHA256fd102542d82fb48b5b405f09a13be22c6743c05d7b34b6d2f3a89dd40cb60043; substitutions 0x1000a070=0x0040f6e0;0x10016507=0x00410737;0x10022068=0x004230ec. Transferred decision: list<string> erase: end is no-op; otherwise save successor, unlink both neighbours, string destructor/free, size--; hidden successor result. Listing SHA256 a39c50e2b24e7f65d3b67c7118f5adfe333f5001daa34c6bdb91d3d670f6ceae. Listing SHA256 1a656283e1c42cb088f2edde1e695632a4598f03424d2fc685e46cb37a90bd03."),
            0x00411650: (53, "library", "stl", "list<string> push_back; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10017420: 26 instructions, template SHA256e3ca6b5c899b9911d8159ad10196d3972bc3a23a3cd516cb0546e576a1eae3d7; owner callee of 100180E0/00412080; substitutions 0x10015bf0=0x0040ff40;0x10015c80=0x0040ffd0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<string> push_back: sentinel position, allocate15BF0, size check15C80, relink tail. Listing SHA256 0c4f5d962677880e731a871c4313c0a1fa5e7af3e3dce29f0e0409089b9d4f2d. Listing SHA256 a633d0b98ce89e59f6b49510f9e8fecf7ebe5bd7afdaaa2ed79f860418d269c8."),
            0x00411690: (63, "library", "stl", "list<string> clear; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10017460, 26 instructions; template SHA2562953b2cfb4176c6a76d59599845d24cad0252f6ca9227e55a85ea6763bea79b8; substitutions 0x1000a070=0x0040f6e0;0x10017480=0x004116b0;0x1001749c=0x004116cc;0x10022068=0x004230ec. Transferred decision: list<string> clear: self-link sentinel, size0, walk saved old chain, destroy strings and free nodes. Listing SHA256 c887a49e28f2941de1cefe29c1f3d104560ede937f158edb8ff2e40eb4ae58cd. Listing SHA256 679a73d50c8ea1657cd0233b0f7423f3524d582b34a8083ddf963a34edfb5932."),
            0x004116D0: (95, "library", "stl", "deque<string>::push_back; Grow map when mapSize<=size+1 via4103A0; compute wrapped offset+size, allocate1C block if absent; nullable placement string copy; size++; RET4. DLL10005160 calls a nullable construction helper instead. Listing SHA256 f95fef911a0aa53ba35d11a5a9c3bd350b34b90de69390d918178917434ecdd3."),
            0x00411730: (276, "library", "stl", "NoCase map unique insert; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x100174A0: 116 instructions, template SHA25689e88716b8659a0a0653ea25e150f2b0edde011e574c4e6ef620c639c02cde21; owner callee of 10017A00/00411C90; callee of 10017AB0/00411D40; substitutions 0x10015890=0x00407210;0x100160b0=0x00410580;0x100174be=0x0041174e;0x100174d2=0x00411762;0x100174d5=0x00411765;0x100174e1=0x00411771;0x100174e4=0x00411774;0x100174ff=0x0041178f;0x10017502=0x00411792;0x10017508=0x00411798;0x1001753e=0x004117ce;0x10017549=0x004117d9;0x1001755b=0x004117eb;0x1001755e=0x004117ee;0x10017568=0x004117f8;0x1001756b=0x004117fb;0x100175a2=0x00411832;0x10022190=0x0042320c. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: NoCase map unique insert: _stricmp descent, predecessor/begin duplicate check, duplicate iterator,false; else160B0 insert iterator,true. Listing SHA256 3a142795a320ce685c96714cc33e843eae196bb15d805939a079b8a1e6a8ab63. Listing SHA256 f9459fed7761653d57dcbcf6bf86bd49209e201f9cc881ab95d8d6fc9ab79b31."),
            0x00411850: (53, "library", "stl", "DllStlAllocator list<pointer> push_back; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x100175C0: 26 instructions, template SHA256e3ca6b5c899b9911d8159ad10196d3972bc3a23a3cd516cb0546e576a1eae3d7; owner callee of 1001AF90/00414E70; substitutions 0x100157c0=0x0040fbc0;0x10015d80=0x004100d0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: DllStlAllocator list<pointer> push_back: allocate157C0, checked increment15D80, relink sentinel/tail. Listing SHA256 a3da8e149ea53b64b1bd4bb014b0e99bac29a9a52442fbf9b9d7b051806bb7aa. Listing SHA256 d62afcf2bf15cabb255b17312de9159ee98fc49875d237b4ddd18be5683233ae."),
            0x00411890: (81, "library", "stl", "map<string,string> recursive erase; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10017600, 33 instructions; template SHA256036f34a9d69cc97697ed23ac0ab64ab3724260ea71c941908847d193b0467af6; substitutions 0x1000a070=0x0040f6e0;0x10017600=0x00411890;0x10017615=0x004118a5;0x10017649=0x004118d9;0x10022068=0x004230ec. Transferred decision: map<string,string> recursive erase: nil45 stop; recurse right, save left, value then key destructors/free, tail-walk left. Listing SHA256 11989674abca21fdf77cf55fa6496337bd09619ea69e4f1b105f3e9df8c94cdd. Listing SHA256 c6c2454ec05a53f001e15587648d98625214f58f871265495ebee2f9c05a208e."),
            0x004118F0: (104, "library", "stl", "list<string> insert range; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10017660: 37 instructions, template SHA2568c589ce1f52a5ff55704555c3de97d9425cdb56cfcc4a639bf04d30cea778404; owner callee of 1001C1A0/00416080; substitutions 0x10016070=0x00410360;0x10017696=0x00411926;0x100176ae=0x0041193e;0x100202a0=0x421c10. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: list<string> insert range: walk source nodes first!=last,16070 insert each before same destination; catch176C8 removes constructed range and rethrows. Listing SHA256 9a017bff739791ebdcd1c6f5cba2f9b3d94ba154f7a7d09f9e4e849a59d902b5. Listing SHA256 b42691d176320868b23722fe0ff4bc945ebdafe35e57fb17d2c029843099faeb."),
            0x00411958: (46, "generated", "cleanup", "list range insertion catch; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x100176C8, 18 instructions; template SHA25661198a822695d6d004de39fc831ff18039db94b065e913432b2e6a31850e7c03; substitutions 0x100164d0=0x00410700;0x100176d5=0x00411965;0x100176ed=0x0041197d;0x1001f402=0x00420e08. Transferred decision: Parent10017660; unlink/destroy successfully inserted string nodes with164D0, then _CxxThrowException(0,0). Listing SHA256 924a886bfc371258814f6bc6899bd3a5b6de2f126e1076093f1b6b46e74509e4. Listing SHA256 d99f11c187247a2014eec75b86b17d8e6037d103bea24fc24647cc80d53ac263."),
            0x00411E60: (176, "library", "stl", "map erase range; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10017BD0: 75 instructions, template SHA25667ccee482d19c31200f7951d038755a17edfc7f52b70c3d68e0607582fd5b0d9; owner callee of 1001AEF0/00414DD0; callee of 1001C310/004161F0; substitutions 0x10016230=0x00405690;0x10017600=0x00411890;0x10017c1b=0x00411eab;0x10017c20=0x00411eb0;0x10017c40=0x00411ed0;0x10017c4c=0x00411edc;0x10017c55=0x00411ee5;0x10017c65=0x00411ef5;0x10017c67=0x00411ef7;0x10017c77=0x00411f07. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: map erase range: whole range recursively destroys root and self-links sentinel/root/extrema,size0; partial increments successor before16230 erase; hidden final iterator. Listing SHA256 6891dc8cc5276bd0f2895a180ae9740bf77e054f188376aeae78742c7368a73f. Listing SHA256 0996b7977b0f54e35ed92b9bbc400d2ba08efd90c8b2e8d63dbb9ab09fcfba14."),
            0x00414DD0: (145, "generated", "implicit-destructor", "OldConsole::Level implicit destructor; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1001AEF0: 57 instructions, template SHA2565d4d87cb380e0f68f938976e82d71360ec638c914b522759a75d3f5261b2b1cd; owner callee of 1001C310/004161F0; substitutions 0x1000a070=0x0040f6e0;0x10017460=0x00411690;0x10017bd0=0x00411e60;0x10022068=0x004230ec. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Three strings reverse64/48/2C, list clear/free sentinel, constants map clear/free then variables map; no user side effects. Listing SHA256 2d12bc5fe47b0527a70753a1d92131c6a5dc4edabdc7315727b73c53de27459a. Listing SHA256 5bb8b20ac9fa495f39b113a400d6f60843bc31c61b3113e23a84866b016cb90b."),
            0x00416650: (33, "generated", "scalar-deleting-destructor", "OldConsole scalar deleting destructor; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1001C770: 14 instructions, template SHA2566ff2d1c45c69141e4a28d2067b2f86638813c9818f103fe96270bfbfae20891c; owner OldConsole vslot00; substitutions 0x1000a070=0x0040f6e0;0x1001c310=0x004161f0;0x1001c78a=0x0041666a. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: CALL1001C310 destructor; flags bit0 delete1000A070; receiver result RET4. Existing exact per-body membership retained. Listing SHA256 06422ec18a8e995d7a7e4b33ff4af2fd55b6e363d1a08b96b20b554281d792fb. Listing SHA256 a96c3bb355f3edf1f23326d23a67ec97f81e85ea5ccfae65c536d31baff607c9."),
            0x00416DE1: (23, "generated", "implicit-destructor", "folded implicit destructor of string-result console bindings; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x1000DA98: 7 instructions, template SHA2561f4f3d03601418ddd72367eafe96ba3f55b5c130ab918e7d71b171360ef67b70; owner callee of 10010322/00417959; substitutions 0x10022068=0x004230ec;0x100239e8=0x4238d0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Destroy string member+A4, restore base vptr100239E8; no user effect beyond member/base destruction. Shared by workingPath/run/listVariables and reflection classes. Listing SHA256 1dd8d3b03c2a4f846cdee70a4085b78b17e12d91da4e13682592bd8ba698618c. Source location tools/tracks/pe_ledger.py:126. Listing SHA256 2d2789716a4718d2453634c0ee25f5b3c37a09542b723cba9dd71ff9c0e7efcb."),
            0x00417959: (31, "generated", "scalar-deleting-destructor", "string-result console binding scalar deleting destructor; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x10010322: 14 instructions, template SHA2569863d3badb57942fcbe721dd8355e89a1f78f79a4cceaf58d29fc03e5f96a59a; owner getActiveMethods vslot00; getArgumentTypes vslot00; getCategory vslot00; getDelta vslot00; getEnumName vslot00; getRange vslot00; getReturnType vslot00; getTypeDescription vslot00; hasBundledType vslot00; hasRange vslot00; isDynamic vslot00; isSetGet vslot00; listConstants vslot00; listVariables vslot00; run vslot00; stringGet vslot00; workingPath vslot00; substitutions 0x1000a070=0x0040f6e0;0x1000da98=0x00416de1;0x1001033a=0x00417971. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: CALL1000DA98; flags bit0 selects operator delete1000A070; return receiver RET4. Listing SHA256 018b892e71bd137109021e778c3a31778bed67e6cca50f9dc5156fa9811821d3. Source location tools/tracks/pe_ledger.py:131. Listing SHA256 c6f9740fe8e9260ef10aa575358c52d9a0862b73424b771a28d419de8afe4da0."),
            0x0041A7C9: (32, "generated", "scalar-deleting-destructor", "scalar-result console binding scalar deleting destructor; Named constructor/vtable instruction correspondence to BF2VoipServer.dll:0x100126A3: 14 instructions, template SHA2563fa21ba8a3a1f7ec4138fbeaa6102270246dd5e5678d4f5e23695e72f99f0e5b; owner AddKeyToTriggerMapping vslot00; InvertMouse vslot00; U32Get vslot00; U32Set vslot00; addAxisToAxisMapping vslot00; addAxisToTriggerMapping vslot00; addButtonAndKeyToAxisMapping vslot00; addButtonToTriggerMapping vslot00; addButtonsToAxisMapping vslot00; addKeyAndButtonToAxisMapping vslot00; addKeysToAxisMapping vslot00; addPath vslot00; allowMultipleFileLoad vslot00; bindKeyToConsoleScript vslot00; boolGet vslot00; boolSet vslot00; copyFile vslot00; create vslot00; deleteControlMap vslot00; deleteFile vslot00; dump vslot00; echo vslot00; echoErrors vslot00; fileExists vslot00; floatGet vslot00; floatSet vslot00; intGet vslot00; intSet vslot00; keyboardSensitivity vslot00; maxCommandHistorySize vslot00; maxHistorySize vslot00; maxLineSize vslot00; mountArchive vslot00; mouseSensitivity vslot00; moveFile vslot00; setActive vslot00; setAxisScale vslot00; setButtonFallTime vslot00; setButtonRiseTime vslot00; setDoubleTapTime vslot00; setInvertAxis vslot00; setPitchFactor vslot00; setYawFactor vslot00; stringSet vslot00; useRelativePaths vslot00; substitutions 0x1000a070=0x0040f6e0;0x100126bc=0x0041a7e2;0x100239e8=0x4238d0. Complete instructions, imported decorated names, ASCII literals, local branch targets, consistent named-table/global mappings checked in binding-pair-proof.json. /Oy-different terminal callees have separate prior reviews (list insert, stream string I/O, conversion helper, CRT constructor iterator and atexit); this does not claim their instruction equality. Transferred DLL decision, instruction sites translated where paired: Restore base vptr100239E8; flags bit0 selects operator delete1000A070; return receiver RET4. Listing SHA256 2b1722e7389e1ab3a46d02cbd9193376c097ae5fb43f493f6a73828a24dfcd61. Source location tools/tracks/pe_ledger.py:134. Listing SHA256 678ea90c69dbcc15ca0bf6a6ee5c29cc4679cfddfcd362fb00e2727716ab5877."),
            0x00404580: (34, "generated", "scalar-deleting-destructor", "System scalar deleting destructor; Restore vptr42404C; flags bit0 deletes through40F6E0; receiver result RET4. Listing SHA256 22250e7521a321bf5a7bee89e9c634de99f62e5eaff9615eba2403d6718daf34."),
            0x004045A2: (27, "library", "stl", "out_of_range constructor; CALL logic_error401000 then vptr4240A8; one string-reference argument RET4. Listing SHA256 4bbf4a2a8ab2a2cd16bd9108d1e21c32337362a79b1343d1443ee036bf2eaf05."),
            0x004045BD: (37, "library", "stl", "out_of_range deleting destructor; vptr4240A8 then logic_error destructor401060; bit0 delete40F6E0; receiver result RET4. Listing SHA256 9d2100f12465cab9c137602c255440c556777967251882b4f2f43f0328905751."),
            0x004046C1: (22, "generated", "implicit-destructor", "Hash<string,string>::Node implicit destructor; Destroy value string+20 then key string+4 (tailcall IAT4230EC); next pointer has no teardown. Listing SHA256 6550dea217cb135e033d2b30e8e3758d507e97c76bf1daeb0ef2530ed4cf876b."),
            0x004048DA: (31, "generated", "scalar-deleting-destructor", "Hash<string,string>::Node scalar deleting destructor; CALL4046C1; bit0 delete40F6E0; receiver result RET4. Listing SHA256 d8a76eb44eb2cdb7317ea4387582a1688072c2f20332230d4502221265c6bf78."),
            0x00404997: (627, "library", "stl", "multimap<string,pointer> erase one; multimap<string,pointer> erase one: reject nil+2D with out_of_range; successor iterator; splice0/1/2-child cases, root/extrema repair; black-height fix mirrored left/right; string teardown/free; decrement nonzero size, hidden successor result. Listing SHA256 35a4c7c1cc659197dbe876b27ff26c05078d7ef8504a5ae05d4e21cf99e5fdff."),
            0x00404C15: (27, "library", "stl", "out_of_range copy constructor; CALL logic_error copy402260 then vptr4240A8; one reference argument RET4. Listing SHA256 ddfa41d76601ae03838d919f24fdebd0b37806aaf8ebd351a3e6b82e6330ad6b."),
            0x00404C95: (83, "library", "stl", "multimap erase range; multimap erase range: whole-range dispatch to clear404C6F; else save/increment before erase404997; return end iterator. Listing SHA256 50b1976ba8fc2e0000cbddd4a20dce9a95cb6d1e7e55e59693d8e32c08d4f156."),
            0x00404CE8: (45, "library", "stl", "multimap destructor; multimap destructor: erase full range404C95 then delete sentinel; clear head and size. Listing SHA256 b0a637f4b6cc122a49d16898062c65175093169fa7a8b09e484f702bc35f3641."),
            0x00404D15: (36, "generated", "implicit-destructor", "ConsoleObjects implicit destructor; List+18 tidy4048F9, multimap+C tidy404CE8, Hash0 clear404932 then buckets delete[]40F6F0. Listing SHA256 2d35b7dc6f4e9cbb24d98d792aca1433eb6ff04e63045fdf00b2b6e187d5e5c7."),
            0x00404D90: (83, "library", "stl", "map left rotation nil+2D; Move pivot.right up, reparent left subtree when nonnil; repair root/head or parent link; pivot.left=old and old.parent=pivot; nil+2D. Listing SHA256 f1ec24d9c493d98e5bde4eb584669d445b3785ac8a007d5b8982a5d5278d2b0c."),
            0x00404DF0: (27, "library", "stl", "map subtree minimum; Follow left+0 until child nil+2D; return previous node. Listing SHA256 fe0023ddb03627b448711560c34a3032e68d47cf719c1644aa0e89e00136b32c."),
            0x00404E10: (83, "library", "stl", "map left rotation nil+45; Move pivot.right up, reparent left subtree when nonnil; repair root/head or parent link; pivot.left=old and old.parent=pivot; nil+45. Listing SHA256 865bc9c57d7a95bd82ef570ebca67642ec36824ffd1221accc10391d2c197ef9."),
            0x00404E70: (27, "library", "stl", "map subtree minimum; Follow left+0 until child nil+45; return previous node. Listing SHA256 a468140dc2730b186fd828783549506f1bff204a448a9e7d9814958a551e93d4."),
            0x00404E90: (83, "library", "stl", "map left rotation nil+35; Move pivot.right up, reparent left subtree when nonnil; repair root/head or parent link; pivot.left=old and old.parent=pivot; nil+35. Listing SHA256 7e5dfdb3021973b34ae533814b0d9fe274969e73faa7d4c35f677f8e9eb1897a."),
            0x00404EF0: (25, "library", "stl", "map subtree maximum; Follow right+8 until child nil+35; return previous node. Listing SHA256 9c27f5d844df5ba9c50abbabb044d72477f3d37aff0029c42afaa5449fc494f3."),
            0x00404F10: (27, "library", "stl", "map subtree minimum; Follow left+0 until child nil+35; return previous node. Listing SHA256 03ff0b3bf631f73d90219088a1649a9027c9c2c7672b686b5548ccddbb43dde4."),
            0x00404F30: (87, "library", "stl", "map right rotation nil+35; Mirror left rotation: pivot.left up, right subtree reparent, root/parent repair, pivot.right=old; nil+35. Listing SHA256 cb202a93a0090d65619ec81fd784bc3e5b64c7f534ca730e87fb8e3a3b1a1230."),
            0x00404F90: (83, "library", "stl", "map left rotation nil+39; Move pivot.right up, reparent left subtree when nonnil; repair root/head or parent link; pivot.left=old and old.parent=pivot; nil+39. Listing SHA256 d02073d8e9f2cc22a924e4b2bed2b0bf8de47ba8cb77cc08580fd184bf87cebf."),
            0x00404FF0: (25, "library", "stl", "map subtree maximum; Follow right+8 until child nil+39; return previous node. Listing SHA256 6620fbb328ae9e7e6d0017943d25602da9086fcb0eb249dd29ae18a8ce9ecf63."),
            0x00405010: (27, "library", "stl", "map subtree minimum; Follow left+0 until child nil+39; return previous node. Listing SHA256 30c92149cd0498641eeb25acc5ab3fde341059eaec9910b91f17f36d408565a0."),
            0x00405030: (75, "library", "stl", "map iterator increment nil+2D; Nil receiver no-op; nonnil right -> minimum; else ascend while right child to first parent; write iterator; nil+2D. Listing SHA256 69614d1f20b08d91d619aded44a8f453297ae2a5a5030c9a774da466d394a8f3."),
            0x00405080: (75, "library", "stl", "map iterator increment nil+45; Nil receiver no-op; nonnil right -> minimum; else ascend while right child to first parent; write iterator; nil+45. Listing SHA256 bc4c91342f3424222f5720708c10c05e3c034e492abccb116632975956352cac."),
            0x004050D0: (75, "library", "stl", "map iterator increment nil+35; Nil receiver no-op; nonnil right -> minimum; else ascend while right child to first parent; write iterator; nil+35. Listing SHA256 b5c1e0f37c77e09979f4a44b32acbe71c92b668c2b262b41579b123be6e9f5b4."),
            0x00405120: (75, "library", "stl", "map iterator increment nil+39; Nil receiver no-op; nonnil right -> minimum; else ascend while right child to first parent; write iterator; nil+39. Listing SHA256 1943cd47ea598622611b10ac43a80d6317f8cc898a2c429bfdf13feb35de662e."),
            0x00405170: (138, "library", "stl", "map sentinel allocation size30; Allocate30; null-aware link0/4/8 construction, color+2C=1, nil+2D=0; owning map ctor later self-links/nil1. Exact catch004051FA frees allocation and rethrows. Listing SHA256 ffdfd439802e2054f0c2cf4c01d49f81b7caa3b56b287d8568a909c7d5445d1e."),
            0x004051FA: (21, "generated", "cleanup", "map sentinel construction catch; Free EBP-18 through40F6E0 then _CxxThrowException(0,0); parent00405170. Listing SHA256 67540ba26c8973357dc61dab961b0e43bb4e002ff33f3ce82fb67f2be4276eda."),
            0x00405210: (138, "library", "stl", "map sentinel allocation size48; Allocate48; null-aware link0/4/8 construction, color+44=1, nil+45=0; owning map ctor later self-links/nil1. Exact catch0040529A frees allocation and rethrows. Listing SHA256 a1ede312a951075d1364e6aa85d5e9fad7e685a96e36cefda3610ad9aa2bc839."),
            0x0040529A: (21, "generated", "cleanup", "map sentinel construction catch; Free EBP-18 through40F6E0 then _CxxThrowException(0,0); parent00405210. Listing SHA256 17988c1a6397f903ad0e15d5f5874483dbc6ab68ad1143f4fe1abb961a62b2fc."),
            0x004052B0: (138, "library", "stl", "map sentinel allocation size38; Allocate38; null-aware link0/4/8 construction, color+34=1, nil+35=0; owning map ctor later self-links/nil1. Exact catch0040533A frees allocation and rethrows. Listing SHA256 9496b75cdfa7ba42451094087de3fce0d70b027b5d9a3f8d5796865414a06936."),
            0x0040533A: (21, "generated", "cleanup", "map sentinel construction catch; Free EBP-18 through40F6E0 then _CxxThrowException(0,0); parent004052B0. Listing SHA256 7ca9ed78437d2b2a32070fd107bd2e7857ba10ea98e8edac673587f46fb23a19."),
            0x00405350: (138, "library", "stl", "map sentinel allocation size3C; Allocate3C; null-aware link0/4/8 construction, color+38=1, nil+39=0; owning map ctor later self-links/nil1. Exact catch004053DA frees allocation and rethrows. Listing SHA256 169e0a38770d22c4e19e31251ba49fee93e9e1f5d02ebed4e3ccc7f8eeaa03f2."),
            0x004053DA: (21, "generated", "cleanup", "map sentinel construction catch; Free EBP-18 through40F6E0 then _CxxThrowException(0,0); parent00405350. Listing SHA256 c3128d7a6c5faf77a37656d96643b5f8c42ece83bb24334e5b5d2863404e988b."),
            0x004053F0: (657, "library", "stl", "map<string,word> erase iterator; Nil+2D invalid iterator throws out_of_range; successor; splice0/1/2 children, head/root/extrema repair; mirrored red/black sibling/far-near nephew rotations; root black; key string destroyed; trivial value; node freed; size decremented only nonzero; return successor. Listing SHA256 f63a0c8836ddbb31c2293e0fab14b5682f7fe2d2c7d731f3ebda71cde4cf9def."),
            0x00405690: (668, "library", "stl", "map<string,string> erase iterator; Nil+45 invalid iterator throws out_of_range; successor; splice0/1/2 children, head/root/extrema repair; mirrored red/black sibling/far-near nephew rotations; root black; key string destroyed; value string destroyed first; node freed; size decremented only nonzero; return successor. Listing SHA256 e241f9b0293e360ea5b0971b614aca67bb43c06b9c81413e0314bc90f88326bc."),
            0x00405930: (657, "library", "stl", "map<string,Vec3> erase iterator; Nil+35 invalid iterator throws out_of_range; successor; splice0/1/2 children, head/root/extrema repair; mirrored red/black sibling/far-near nephew rotations; root black; key string destroyed; trivial value; node freed; size decremented only nonzero; return successor. Listing SHA256 dcc0830ef0ea167a578b7b8903819335ad5477eb00230e8c2127c5e1a0615456."),
            0x00405BD0: (657, "library", "stl", "map<string,Vec4> erase iterator; Nil+39 invalid iterator throws out_of_range; successor; splice0/1/2 children, head/root/extrema repair; mirrored red/black sibling/far-near nephew rotations; root black; key string destroyed; trivial value; node freed; size decremented only nonzero; return successor. Listing SHA256 63044dd1cf3f5c07ac9482d2f544e2f34114652f71e6ac5798af0028e7eea4d4."),
            0x00405E70: (65, "library", "stl", "map recursive erase; Nil+2D stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 ec8ec37396a8ce988252c07b046ba9fe50c3e3b2291ec4d7c6132638596bea05."),
            0x00405EC0: (65, "library", "stl", "map recursive erase; Nil+2D stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 ff469553727307e9a8a4ffc1d2db42bfc76051a9cb9aea0691dadfacc436d072."),
            0x00405F10: (65, "library", "stl", "map recursive erase; Nil+2D stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 7d2b4811dbc597656d96a2c91e2cbef37c29f18da2f5e1f27a90cc1ea1a11ea1."),
            0x00405F60: (81, "library", "stl", "map recursive erase; Nil+45 stops; recurse right, save left, destroy value string then key string and free current; tail-walk left. Listing SHA256 15bc218744e480e674e169fd1365556923ef08cb91ffda1971d6afee565c6ee8."),
            0x00405FC0: (65, "library", "stl", "map recursive erase; Nil+2D stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 d4eca1459385b558a615b76e5fed28cd4834d05daf635f4e183aef2cb90f32ec."),
            0x00406010: (65, "library", "stl", "map recursive erase; Nil+35 stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 ac15dd011b29aee23f23f3cad62f1920c4de9b10cc7df33d8d7b0d1b26ec5c68."),
            0x00406060: (65, "library", "stl", "map recursive erase; Nil+39 stops; recurse right, save left, destroy key string and free current; tail-walk left. Listing SHA256 a7c600c8b58f508a8751ce3f048b6a0669bf0825be47610b6a5deea8bb56b024."),
            0x004060B0: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00405E70 then self-link head/root/extrema, size0; partial -> advance iterator with nil+2D, erase one; hidden result final iterator. Listing SHA256 c55255f84aa06d788285a365a89313be1199b06c3aca0150bdabbb6db45c88f2."),
            0x00406170: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00405EC0 then self-link head/root/extrema, size0; partial -> advance iterator with nil+2D, erase one; hidden result final iterator. Listing SHA256 1d7339c2b2a4b75abdbd59b5b94672672123a420bb12b946f34e532bbe4677e6."),
            0x00406230: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00405F10 then self-link head/root/extrema, size0; partial -> advance iterator with nil+2D, erase one; hidden result final iterator. Listing SHA256 6d7534720bc46ce691e500aecb68d6df07ce9c24869406ea938c1a895fa99c1b."),
            0x004062F0: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00405F60 then self-link head/root/extrema, size0; partial -> advance iterator with nil+45, erase one; hidden result final iterator. Listing SHA256 f9665c9dcc98697422c66b9c1413e0ca764a90bc42aaf7494596ff413c14fee5."),
            0x004063B0: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00405FC0 then self-link head/root/extrema, size0; partial -> advance iterator with nil+2D, erase one; hidden result final iterator. Listing SHA256 2172c0686766e803e4c5502f29214526371e1d66ad75099ba075bebe4ecdc659."),
            0x00406470: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00406010 then self-link head/root/extrema, size0; partial -> advance iterator with nil+35, erase one; hidden result final iterator. Listing SHA256 6e6706422d257bb23b2c969febb6c23bbaf389a3874d6240d70da77261cf11e9."),
            0x00406530: (176, "library", "stl", "map erase range; Whole begin/end -> recursive erase00406060 then self-link head/root/extrema, size0; partial -> advance iterator with nil+39, erase one; hidden result final iterator. Listing SHA256 f5dbd5f3ed3c120a382bcb87d305343e3541e9cedbf253cb584bf922f86501e4."),
            0x00406800: (65, "library", "stl", "map lower_bound; nil+2D; imported string operator<; node<input right else save/left; return head if no candidate. Listing SHA256 94d76c36b4e381d92582e0369bc85086346ea25409ee2656b3c585c3187430a4."),
            0x00406910: (85, "library", "stl", "map find; lower_bound00406970; nil/end check; imported string less(input,node key) rejects non-equal; hidden iterator head on absent; nil+45. Listing SHA256 24ff07b763310804fc78dac15aea2d4c3a7c0e1fc86120b84c4d6ca4c9d8e588."),
            0x00406970: (65, "library", "stl", "map lower_bound; nil+45; imported string operator<; node<input right else save/left; return head if no candidate. Listing SHA256 e2ef21fcdd03bd265b221e31640e43570e188d63c983c0364ed5025432715a7f."),
            0x00406A80: (85, "library", "stl", "map find; lower_bound00406AE0; nil/end check; imported string less(input,node key) rejects non-equal; hidden iterator head on absent; nil+35. Listing SHA256 48533db1e1f070ae4e6be248c0d09706f644e3b8c3df297803451e8f30b3010b."),
            0x00406AE0: (65, "library", "stl", "map lower_bound; nil+35; imported string operator<; node<input right else save/left; return head if no candidate. Listing SHA256 e8ec69708a98bcff33349e982b4998469f021a38edba7450f72baa812690c04c."),
            0x00406B90: (65, "library", "stl", "map lower_bound; nil+39; imported string operator<; node<input right else save/left; return head if no candidate. Listing SHA256 9113e1c3a239b10a99eb9f0bf80e4d9e837f527b47b880e9057e812bc0218ef9."),
            0x00406C20: (141, "library", "stl", "map node allocation/copy word; Allocate30; next/parent/right from caller, key deep-copy and word value at+28; color+2C from caller; nil+2D=0. EH catch00406CAD. Listing SHA256 636c528b2ab3969e7a90ccb3171c02515e9fc89ab54bb5232763cb8357298eae."),
            0x00406CAD: (21, "generated", "cleanup", "map node construction catch; Free EBP-14 through40F6E0 then _CxxThrowException(0,0); parent00406C20. Listing SHA256 870386a633ae40d4386f7ffd73150dab20b1a853714f623a68fff5cb12ca82d7."),
            0x00406E30: (179, "library", "stl", "map insert unique; Descend using key<node; leaf side; begin special case else predecessor; node<input allows insertion; duplicate returns existing iterator,false; insert returns new iterator,true. nil+2D. Listing SHA256 0d65b134b1be8d2fa24c0fea5a6d7e27c394eb601936c463fb245299ccc39c73."),
            0x00406EF0: (364, "library", "stl", "map node insert and rebalance; Unsigned size>7FFFFFD throws length_error map/set<T> too long; allocate node00406C20, link root/left/right and extrema, size++; mirrored parent/uncle red-black cases with rotations, root black. nil+2D/color+2C. Listing SHA256 04043979d6fc372d56351053c5aa19ff1a1571e7d3b7f8255c5fa19073409ab6."),
            0x00407150: (179, "library", "stl", "map insert unique; Descend using key<node; leaf side; begin special case else predecessor; node<input allows insertion; duplicate returns existing iterator,false; insert returns new iterator,true. nil+45. Listing SHA256 56b866ec07441bf1f08fa82a3f4b47d2eb9aaac63591e049df1e3818add8c89f."),
            0x00407210: (81, "library", "stl", "map iterator decrement; Head/nil ->rightmost; nonnil left ->max; else ascend while left child, preserving nil behavior; nil+45. Listing SHA256 e963684c442b2d0351c33c316b91e19189141840d69921b76c7b03219e0a71e9."),
            0x00407270: (364, "library", "stl", "map node insert and rebalance; Unsigned size>4924922 throws length_error map/set<T> too long; allocate node004073E0, link root/left/right and extrema, size++; mirrored parent/uncle red-black cases with rotations, root black. nil+45/color+44. Listing SHA256 03792c36ad3def3793a1a132bce617c119e24bc8529a2a88948ce5500ca4061e."),
            0x004073E0: (148, "library", "stl", "map node allocation/copy string; Allocate48; next/parent/right from caller, key deep-copy and string value at+28; color+44 from caller; nil+45=0. EH catch00407474. Listing SHA256 b4e03aaa197d4bad79fc0968b63fb8a62382727186c335103066fd0a23e289d8."),
            0x00407474: (21, "generated", "cleanup", "map node construction catch; Free EBP-14 through40F6E0 then _CxxThrowException(0,0); parent004073E0. Listing SHA256 d05d33f336fd82f23323b44b638a0752df08aaaaaaf493a5b2782eaef3a1539c."),
            0x00407540: (179, "library", "stl", "map insert unique; Descend using key<node; leaf side; begin special case else predecessor; node<input allows insertion; duplicate returns existing iterator,false; insert returns new iterator,true. nil+2D. Listing SHA256 b648fa3aa6a5a6118b36a5bb7fea5549acd4e28a8fc473513b5f81400bcc04b9."),
            0x00407600: (364, "library", "stl", "map node insert and rebalance; Unsigned size>7FFFFFD throws length_error map/set<T> too long; allocate node00407770, link root/left/right and extrema, size++; mirrored parent/uncle red-black cases with rotations, root black. nil+2D/color+2C. Listing SHA256 fb415224e8e5861ac30e884b80d7e9d560b37e2b8aea30813067600fe6b97187."),
            0x00407770: (141, "library", "stl", "map node allocation/copy byte; Allocate30; next/parent/right from caller, key deep-copy and byte value at+28; color+2C from caller; nil+2D=0. EH catch004077FD. Listing SHA256 520d63267223061eea81b0265883e89dfebc7d9ab1146c61b9b2c9d6bfe07e05."),
            0x004077FD: (21, "generated", "cleanup", "map node construction catch; Free EBP-14 through40F6E0 then _CxxThrowException(0,0); parent00407770. Listing SHA256 570077aaa195863e1347e6d297ccbc6a6d8a1bb1f5ca6885e100f7289a53dd93."),
            0x004078F0: (28, "generated", "implicit-copy-constructor", "Math::Vec3 implicit copy; MOV first word; FLD/FSTP other two float words; return receiver RET4; no scalar arithmetic. Listing SHA256 f0e345031cdbff4af73deff655064fce3470fe5bcdba270fd6da1772e20103b9."),
            0x00407910: (43, "library", "stl", "pair<string,Vec3> copy constructor; Deep string copy then copy vector words+1C/+20/+24 via MOV and FLD/FSTP; no arithmetic; return receiver RET4. Listing SHA256 9705fad30f79d24413b291cbe99187a50444bc8e669310e92c66cd548f668e08."),
            0x00407940: (179, "library", "stl", "map insert unique; Descend using key<node; leaf side; begin special case else predecessor; node<input allows insertion; duplicate returns existing iterator,false; insert returns new iterator,true. nil+35. Listing SHA256 b580dacc04e74328ffe44e624e4b7b10ae56ce87c9b7a88b55c2c770ad3e8dc9."),
            0x00407A00: (81, "library", "stl", "map iterator decrement; Head/nil ->rightmost; nonnil left ->max; else ascend while left child, preserving nil behavior; nil+35. Listing SHA256 5f7454d7c125cceeebfd43c2fd5ffd71b42c154cf2a1367384a29090a0766770."),
            0x00407A60: (364, "library", "stl", "map node insert and rebalance; Unsigned size>6666664 throws length_error map/set<T> too long; allocate node00407BD0, link root/left/right and extrema, size++; mirrored parent/uncle red-black cases with rotations, root black. nil+35/color+34. Listing SHA256 028ae0cf3689792130abfdb2d7d8e764b15b7a5c0c6d2cc32532fe602372dbf9."),
            0x00407BD0: (129, "library", "stl", "map node allocation/copy Vec3; Allocate38; next/parent/right from caller, key deep-copy and Vec3 value at+28; color+34 from caller; nil+35=0. EH catch00407C51. Listing SHA256 56f6432b10ff65c2fcc2190f37149a1c3ef6ac573e2f391dda55815a860aec7b."),
            0x00407C51: (21, "generated", "cleanup", "map node construction catch; Free EBP-14 through40F6E0 then _CxxThrowException(0,0); parent00407BD0. Listing SHA256 9a2fca2ccb71cc130512e15b96bc288a3ec4077b5363cc890791b19222339f8f."),
            0x00407D40: (34, "generated", "implicit-copy-constructor", "Math::Vec4 implicit copy/assignment; MOV first word; FLD/FSTP remaining three float words; return receiver RET4; no arithmetic. Listing SHA256 2a7561b1db6e8b0c88b711835f415c2b35d83ff5bff4d1934d5932397832246d."),
            0x00407D70: (179, "library", "stl", "map insert unique; Descend using key<node; leaf side; begin special case else predecessor; node<input allows insertion; duplicate returns existing iterator,false; insert returns new iterator,true. nil+39. Listing SHA256 cf6c69b5a5528ddc2f76ba5bfd3d3ad02d240e3ddd2612d40e17dd09cd7c34e5."),
            0x00407E30: (81, "library", "stl", "map iterator decrement; Head/nil ->rightmost; nonnil left ->max; else ascend while left child, preserving nil behavior; nil+39. Listing SHA256 015f31daea04a58bdb806b92249c8c2d073cfa51ce6b3d4425a4152380387c66."),
            0x00407E90: (364, "library", "stl", "map node insert and rebalance; Unsigned size>5D1745B throws length_error map/set<T> too long; allocate node00408000, link root/left/right and extrema, size++; mirrored parent/uncle red-black cases with rotations, root black. nil+39/color+38. Listing SHA256 15455474c5c17bfa1dcb094fd025769c32176ad56f48bc9de8dbd9bd0c7c5c5c."),
            0x00408000: (147, "library", "stl", "map node allocation/copy Vec4; Allocate3C; next/parent/right from caller, key deep-copy and Vec4 value at+28; color+38 from caller; nil+39=0. EH catch00408093. Listing SHA256 c8dd158d3529ed19d58a6d1410cead55dd7d8caf7b4ee6ef8241816a3734c753."),
            0x00408093: (21, "generated", "cleanup", "map node construction catch; Free EBP-14 through40F6E0 then _CxxThrowException(0,0); parent00408000. Listing SHA256 c792057330d26335021113ae1fa702b0f106a42b01d75614232d833674816bda."),
            0x004080C0: (90, "library", "stl", "map erase key; upper_bound004092F0/lower_bound00406800; count iterator distance with nil+2D increments, erase_range004060B0; return removed count. Listing SHA256 cb36dcc74b788c761a28f31c07fa500c64f46d7e777a85d541f1a614ffbd268a."),
            0x00408130: (90, "library", "stl", "map erase key; upper_bound004092F0/lower_bound00406800; count iterator distance with nil+2D increments, erase_range00406170; return removed count. Listing SHA256 391027198def66813f0e7e7b7a040d42aa6a70043f0e284c2b598c0735a0dae5."),
            0x004081A0: (90, "library", "stl", "map erase key; upper_bound004092F0/lower_bound00406800; count iterator distance with nil+2D increments, erase_range00406230; return removed count. Listing SHA256 4dbb950f28f9680ddc35c21dc685d2e6c27002f45d4996097fa84ad7648f2154."),
            0x00408210: (90, "library", "stl", "map erase key; upper_bound00408270/lower_bound00406970; count iterator distance with nil+45 increments, erase_range004062F0; return removed count. Listing SHA256 a0673b9107375cf720108a7f913c1f0a285bc02a353469325bc5bce495b39e15."),
            0x00408270: (65, "library", "stl", "map upper_bound; nil+45; imported string operator<; input<node saves/left else right; return head if no candidate. Listing SHA256 7ade104164daaf7a8742848774c19b83f3b2ff0fd9f6fb56a78707de9a6ce046."),
            0x004082D0: (90, "library", "stl", "map erase key; upper_bound004092F0/lower_bound00406800; count iterator distance with nil+2D increments, erase_range004063B0; return removed count. Listing SHA256 d119f55b56f5ef7696ab88f2cb18b9a8ad361328025ef892ddcaa1ddb27aadaa."),
            0x00408340: (90, "library", "stl", "map erase key; upper_bound004083A0/lower_bound00406AE0; count iterator distance with nil+35 increments, erase_range00406470; return removed count. Listing SHA256 345248541d52770b3ad7fb569204d0fda58949d1f65cef2ea8249253ebd7ae0d."),
            0x004083A0: (65, "library", "stl", "map upper_bound; nil+35; imported string operator<; input<node saves/left else right; return head if no candidate. Listing SHA256 e02598141c7016ff31d54629425e979c625448915aad456c74c0d434dfca7878."),
            0x00408400: (90, "library", "stl", "map erase key; upper_bound00408460/lower_bound00406B90; count iterator distance with nil+39 increments, erase_range00406530; return removed count. Listing SHA256 492cf7b3a551fbb46d063d6eb62e32ceb11c4a8be831c5c23a17168cbda30bcf."),
            0x00408460: (65, "library", "stl", "map upper_bound; nil+39; imported string operator<; input<node saves/left else right; return head if no candidate. Listing SHA256 1875572ecb04d37f6dda6e7bd8c408d2d1f8d404b78c95a8a571722ea9a653d0."),
            0x004085F0: (33, "generated", "scalar-deleting-destructor", "SettingsRepostitory scalar deleting destructor; CALL4065F0; flags bit0 delete40F6E0; receiver result RET4. Listing SHA256 61dbb45e2249e0a11441809bfea9108e948f5a26a16b6952ed46dbbffa335c71."),
            0x0041A080: (68, "library", "stl", "set<string>::find; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10010F2F, 29 instructions; template SHA2561d6248bd7e305fc8b3687e293698d78e2039335669e3c6b1b5e5708d932b7e60; substitutions 0x10010f5e=0x0041a0af;0x10010f67=0x0041a0b8;0x10010f73=0x0041a0c4;0x10022174=0x004231b8. Transferred decision: Call lower_bound10010F73; nil+29; imported string less(input,candidate.key) rejects non-equal candidate; hidden iterator result. Listing SHA256 5a22c6d7cf53abefd883a573d17452ee382a8904ccb8b9f5162e62850afcfb0d. Listing SHA256 7421a91c8d5c81803eacce59800db31e2c7566ef6fca24c3e3e7f3fd9796cdcb."),
            0x0041A0C4: (57, "library", "stl", "set<string>::lower_bound; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x10010F73, 27 instructions; template SHA2563050034d5184bd7b8b3f06b15652edac1f4cc6e9ab1071cd028d8cbe30f3db83; substitutions 0x10010f82=0x0041a0d3;0x10010f9a=0x0041a0eb;0x10010f9e=0x0041a0ef;0x10022174=0x004231b8. Transferred decision: Root/head+4, nil+29; imported string less(node.key,input) goes right else save candidate/left; return head if absent. Listing SHA256 ce790e2ac40b48f2bc499e209419a6327fc1dc82ea61838bb8e1bcc2834b39b9. Listing SHA256 0267af4aa5134ced937e6eb50ee5afc9053f7a4aad9e074a3fb142428b91bc25."),
            0x0041B5C9: (76, "library", "stl", "pair<string,string> default construction; Exact whole-instruction/call-graph pair BF2VoipServer.dll:0x100132D7, 26 instructions; template SHA256412b40fdc6db2bd3530cc83cc4473b95ca52f905a715be41263de0a605ee6b26; substitutions 0x10022064=0x004230e8;0x10022068=0x004230ec;0x100220dc=0x00423194. Transferred decision: Default temporary second then first, copy both into hidden pair result, destroy temporaries; RET4. Listing SHA256 b51c9190e2bc96e885ff43cd61fa2e2552a327273cfe3e6700132afe3aaf12c3. Listing SHA256 4532c1597c6e04dc4774ab4d1e24db88fbae8978432f72f1266a80ef77459336."),
            0x004021A0: (33, "library", "stl", "vector<string> size; Null first=>0 else (last-first)/28; magic92492493; full DLL1000C640 pair."),
            0x004021D0: (106, "library", "stl", "vector length error; SEH frame; vector<T> too long, logic_error/length_error construction, ThrowInfo428DC8; nonreturn throw."),
            0x00402260: (88, "library", "stl", "logic_error copy constructor; Copy exception base then string+C, restore own vptr423848; SEH base cleanup; return this RET4."),
            0x004022C0: (238, "library", "stl", "use_facet<ctype<char>>; Lockit0; allocate locale id under nested lock, Getfacet; fallback cached facet or _Getcat; bad_cast on -1; cache/Incref/Register then unlock."),
            0x004023B0: (116, "library", "stl", "string+string; Copy left into temporary, append right, copy into hidden result, destroy temp; SEH guard."),
            0x00402430: (116, "library", "stl", "char*+string; Construct temporary from char*, append string, copy into hidden result, destroy temp."),
            0x004024B0: (116, "library", "stl", "string+char*; Copy string temporary, append char*, copy hidden result, destroy temp."),
            0x00402530: (29, "library", "stl", "fill dword; First!=last store repeated referenced dword and advance4; RET4."),
            0x00402550: (99, "library", "stl", "istream sentry constructor; Store stream; adjusted streambuf nullable mutex Lock; _Ipfx(bool); cache Boolean; EH unlock; RET8."),
            0x004025C0: (133, "library", "stl", "ostream sentry constructor; Nullable streambuf Lock; if good and tied stream nonnull flush tie; cache good; EH unlock; RET4."),
            0x00402650: (102, "library", "stl", "ostream sentry destructor; If !uncaught_exception call _Osfx, then nullable adjusted streambuf Unlock; EH unlock cleanup."),
            0x004026C0: (28, "library", "stl", "length_error copy constructor; Call logic_error copy402260 then derived vptr423850; return this RET4."),
            0x004026E0: (87, "library", "stl", "map<ushort,client> iterator increment; Nil+49 check; right subtree minimum or parent climb; no application packet semantics."),
            0x00402740: (271, "library", "stl", "istream string extraction; Sentry, locale ctype facet, erase string, width/max_size bound, sgetc/snextc and whitespace mask48; eof/fail/bad handling, width0, unlock."),
            0x0040284F: (42, "library", "stl", "istream extraction catch; Clear badbit4 with rethrow=true, return continuation402879; parent402740 EH421741."),
            0x0040287C: (111, "library", "stl", "istream extraction epilogue; Width0; failbit2 if no chars; nullable rdbuf badbit4; ios clear; unlock sentry and restore FS; shared tail of402740, not separate engine function."),
            0x004028F0: (334, "library", "stl", "ostream string insertion; Width padding left/right via flags1C0==40; sputc characters and fill; badbit on EOF; width reset, sentry epilogue."),
            0x00402A41: (42, "library", "stl", "ostream insertion catch; Clear badbit4 with rethrow=true then return402A6B continuation; parent4028F0 EH421760."),
            0x00402A6E: (122, "library", "stl", "ostream insertion epilogue; Merge state, nullable rdbuf badbit; !uncaught_exception Osfx; mutex Unlock and FS restore; shared parent4028F0 tail."),
            0x00402AF0: (36, "library", "stl", "dword copy backward; Compute (last-first)/4; memmove to output-count*4; no element constructors."),
            0x00402BB0: (44, "library", "stl", "dword copy; memmove count*4; return output+count*4."),
            0x00402BE0: (43, "library", "stl", "dword uninitialized fill; Count loop copies repeated dword then returns output+count*4."),
            0x00402C10: (480, "library", "stl", "vector<dword> fill insert; Zero count no-op; max_size3FFFFFFF; grow1.5x with overflow branch; allocate/copy/fill/copy and free old; spare-capacity tail<count vs tail>=count branches."),
            0x00402E20: (37, "library", "stl", "string destroy range; Forward string destructor stride28 until last; same DLL1000C880 full pair."),
            0x00402E50: (63, "library", "stl", "vector<string> tidy; Null first guard, destroy range stride28/free first; zero pointer triple; DLL1000C8B0 pair."),
            0x00402E90: (5, "library", "stl", "vector<string> tidy forwarding tail; JMP402E50 (5 bytes); supplied row not marked thunk, library forwarding only."),
            0x00402E95: (29, "generated", "scalar-deleting-destructor", "ConsoleObject deleting destructor; Restore pure-interface vptr4238D0; TEST flag bit0 then optional free; return this RET4."),
            0x0040300D: (24, "library", "stl", "list<pointer> sentinel allocation; Allocate12, next/prev=self with placement null tests."),
            0x00403025: (45, "library", "stl", "list<pointer> clear; Reset sentinel and size, free old chain; exact DLL1000C221 pair."),
            0x00403052: (37, "library", "stl", "list<pointer> node allocation; Allocate12, nullable placement copies next/prev and data dword."),
            0x00403077: (102, "library", "stl", "list<pointer> checked increment; max_size3FFFFFFF-size overflow throws list<T> too long; else increment size+8; EH frame."),
            0x004030DD: (47, "library", "stl", "list<pointer> insert node; Allocate node with position and previous, increment count, repair previous/next links; RET8."),
            0x0040310C: (23, "library", "stl", "list<pointer> tidy; Clear403025, free head and zero head; exact DLL1000C271 pair."),
            0x004031ED: (55, "library", "stl", "pair<string,string> destructor; Second string+1C destroyed before first, SEH cleanup; no custom authored behavior."),
            0x00403623: (28, "generated", "scalar-deleting-destructor", "ConsoleObjectBaseImpl deleting destructor clone; Base destructor402EF8 then flag bit0 conditional free; return receiver RET4."),
            0x004045E2: (42, "library", "crt", "CRT vector destructor iterator; Exact whole-instruction pair BF2VoipServer.dll:0x1000BEBF (21 instructions, template SHA256 6c9c87a6a645dda3b9bee363ad67122ad5e0e3c44eb7206d726e97902dc0a393); substitutions 0x1000bed8=0x004045fb;0x1000bee4=0x00404607. Independently reviewed source body: Start=base+stride*count; negative/zero count skip; reverse loop subtract stride, call thiscall destructor; RET16. Same complete checked pair EXE0x004045E2."),
            0x0040460C: (71, "library", "stl", "multimap<string,pointer> right rotate; Exact whole-instruction pair BF2VoipServer.dll:0x1000BEE9 (29 instructions, template SHA256 0f203fa4accddbffba4444c3eb463ce5d9e1890912d67809e43c397c20b643a1); substitutions 0x1000bf03=0x00404626;0x1000bf17=0x0040463a;0x1000bf24=0x00404647;0x1000bf26=0x00404649. Independently reviewed source body: Pivot left link, reparent its right subtree unless nil+2D, repair root/head or parent right/left; pivot.right=old, old.parent=pivot; RET4."),
            0x00404653: (54, "library", "stl", "multimap<string,pointer> iterator increment; Exact whole-instruction pair BF2VoipServer.dll:0x1000BF30 (26 instructions, template SHA256 3bde06a8a6240421ac2875dd6f7238e29956ccd7f913b369ebd973a88802ddde); substitutions 0x1000bf44=0x00404667;0x1000bf46=0x00404669;0x1000bf51=0x00404674;0x1000bf5a=0x0040467d;0x1000bf62=0x00404685;0x1000bf64=0x00404687. Independently reviewed source body: Nil+2D guards; right subtree descend left to minimum, else climb parent while right-child; write iterator once on exit."),
            0x0040486A: (43, "library", "stl", "DllStlAllocator list<pointer> clear; Exact whole-instruction pair BF2VoipServer.dll:0x1000C131 (19 instructions, template SHA256 cf4f50d43521449429f8b5ea9bdad9b4dc816181f72675a6d03435989204d3b4); substitutions 0x1000c14b=0x00404884;0x1000c15a=0x00404893;0x1000d2d0=0x0040ed20. Independently reviewed source body: Reset sentinel next/prev and size; follow old chain, destroy/free each node via allocator wrapper0x1000D2D0; exact pair EXE0x0040486A."),
            0x00404895: (69, "library", "stl", "multimap<string,pointer> left rotate; Exact whole-instruction pair BF2VoipServer.dll:0x1000C15C (29 instructions, template SHA256 255ba233757dfdcb1ef51373581f4b4a54ed9cee1eeec2eb08a2a211f9d1beb1); substitutions 0x1000c176=0x004048af;0x1000c18a=0x004048c3;0x1000c195=0x004048ce;0x1000c198=0x004048d1. Independently reviewed source body: Mirror0x1000BEE9; nil+2D subtree guard, root/head repair, parent left/right repair; pivot.left=old; RET4."),
            0x004048F9: (22, "library", "stl", "DllStlAllocator list<pointer> tidy; Exact whole-instruction pair BF2VoipServer.dll:0x1000C1A1 (8 instructions, template SHA256 e583042c026a56495fd0afbf116ab87c69cdc8070bb948b3bb7940001a8107c1); substitutions 0x1000c131=0x0040486a;0x1000d2d0=0x0040ed20. Independently reviewed source body: Clear0x1000C131 then deallocate head through0x1000D2D0, zero head; same EXE0x004048F9."),
            0x0040490F: (35, "library", "stl", "multimap<string,pointer> node destroy; Exact whole-instruction pair BF2VoipServer.dll:0x1000C24E (15 instructions, template SHA256 05a1aa38250190e0085cc74e32ad5dad48c0acfcace81536ee982e0fbae2a9b4); substitutions 0x1000a070=0x0040f6e0;0x1000c26a=0x0040492b;0x10022068=0x004230ec. Independently reviewed source body: Destroy string at node+C, conditional bit0 deallocation; returns node RET4. Node payload pointer+28 has no destructor."),
            0x00404C30: (63, "library", "stl", "multimap<string,pointer> recursive erase; Exact whole-instruction pair BF2VoipServer.dll:0x1000C52F (27 instructions, template SHA256 8c15d2a85bdb5899c381ac4eb51b432d7e96ffc68395f628e0ab18bf7040d571); substitutions 0x1000a070=0x0040f6e0;0x1000c24e=0x0040490f;0x1000c52f=0x00404c30;0x1000c543=0x00404c44;0x1000c568=0x00404c69. Independently reviewed source body: Nil+2D stop; recurse right, destroy/free current string node, tail-walk left; pair EXE0x00404C30."),
            0x00404C6F: (38, "library", "stl", "multimap<string,pointer> clear; Exact whole-instruction pair BF2VoipServer.dll:0x1000C56E (17 instructions, template SHA256 82fd248684792ac2343cb5b29522e42c901d1a07c82729316131e89db859227d); substitutions 0x1000c52f=0x00404c30. Independently reviewed source body: Erase root with0x1000C52F then self-link root/left/right and size0; pair EXE0x00404C6F."),
            0x00409180: (40, "library", "stl", "string fill; Exact whole-instruction pair BF2VoipServer.dll:0x1000C6C0 (21 instructions, template SHA256 94ecc839bf978c5490e91abd4e57400661cad395ad55b709547d910fe385d9ee); substitutions 0x1000c6d1=0x00409191;0x1000c6e2=0x004091a2;0x100220d8=0x004231b4. Independently reviewed source body: Forward assignment loop first!=last stride28, same value reference each time, RET4; pair EXE0x00409180."),
            0x00409250: (54, "library", "stl", "string copy backward; Exact whole-instruction pair BF2VoipServer.dll:0x1000C6F0 (28 instructions, template SHA256 755f3d122066ab6d46997219b321daab399840aa08703a2c575423d6b9167f3f); substitutions 0x1000c701=0x00409261;0x1000c71d=0x0040927d;0x100220d8=0x004231b4. Independently reviewed source body: Predecrement input/end and output by28, assign, stop at first, returns resulting output; empty returns initial output; RET8."),
            0x00409CAE: (34, "generated", "cleanup", "string uninitialized copy catch; Exact whole-instruction pair BF2VoipServer.dll:0x1000C79E (12 instructions, template SHA256 9c68038ad93f7a07092875316d1abfbb40869204486c32ddf3bdeec7f56f1d52); substitutions 0x1000c7a8=0x00409cb8;0x1000c7b7=0x00409cc7;0x1001f402=0x00420e08;0x10022068=0x004230ec. Independently reviewed source body: Destroy constructed range EBP-18..EBP+8 stride28 via imported string destructor, then _CxxThrowException(0,0); EH handler100201D0 parent1000C730."),
            0x0040A82D: (34, "generated", "cleanup", "string uninitialized fill catch; Exact whole-instruction pair BF2VoipServer.dll:0x1000C83D (12 instructions, template SHA256 e5ecbd795f40f46c49e0d469e46724d580936411ad9816842499d5d319c827fb); substitutions 0x1000c847=0x0040a837;0x1000c856=0x0040a846;0x1001f402=0x00420e08;0x10022068=0x004230ec. Independently reviewed source body: Destroy constructed range EBP-18..EBP-14 stride28 then _CxxThrowException(0,0); EH handler100201E0 parent1000C7D0."),
            0x0040BD6A: (34, "generated", "cleanup", "vector<string> realloc cleanup catch; Exact whole-instruction pair DLL1000CAEA (12 instructions, template b4bea9a90ba19a002131c2b9f52ce29410eccd1c48d9921f2dfd1f2864409f94); destroy allocated prefix, bf_free allocated block then rethrow; accepted substitutions retained in pairs.tsv."),
            0x0040BE24: (45, "generated", "cleanup", "vector<string> inplace insertion catch; Exact whole-instruction pair DLL1000CBA4 (16 instructions, template 8efd9d604e43fb22d41fc0a71cee40f1bccd65753a1cfe0ae13e1fc10ca491b5); destroy inserted-tail range then rethrow, no free; accepted substitutions retained in pairs.tsv."),
            0x0040E120: (103, "library", "stl", "multimap<string,pointer> upper_bound; Exact whole-instruction pair BF2VoipServer.dll:0x1000CF00 (43 instructions, template SHA256 5a485fe926f76cded2361ebcfdea6947b28b9969322afdf8df62da40513a73d7); substitutions 0x1000cf20=0x0040e140;0x1000cf2f=0x0040e14f;0x1000cf32=0x0040e152;0x1000cf3e=0x0040e15e;0x1000cf40=0x0040e160;0x1000cf55=0x0040e175;0x1000cf58=0x0040e178;0x1000cf5f=0x0040e17f;0x10022190=0x0042320c. Independently reviewed source body: _stricmp(input,node key)<0 saves candidate and descends left; else right; nil/head exit."),
            0x0041E8B0: (103, "library", "stl", "multimap<string,pointer> lower_bound; Exact whole-instruction pair BF2VoipServer.dll:0x1000CE90 (43 instructions, template SHA256 c5daa1bdfbb50367d40cdbbbe1f8de139badd42157f3195d1fd0df7f026c5d3e); substitutions 0x1000ceb0=0x0041e8d0;0x1000cec1=0x0041e8e1;0x1000cec3=0x0041e8e3;0x1000cecd=0x0041e8ed;0x1000ced0=0x0041e8f0;0x1000cee4=0x0041e904;0x1000cee8=0x0041e908;0x1000ceef=0x0041e90f;0x10022190=0x0042320c. Independently reviewed source body: Root+4, nil+2D; _stricmp(node key,input) <0 descends right else saves candidate and left; return head on no candidate."),
            0x0042267A: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432180; fall through shared string-destructor IAT tail0x0042267F (separate skip row); exact receiver constructed in0x0041722E before PUSH callback at0x0041725B and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x0042268F: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004321A0; fall through shared string-destructor IAT tail0x00422694 (separate skip row); exact receiver constructed in0x00417978 before PUSH callback at0x00417B27 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x0042269A: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004321BC; fall through shared string-destructor IAT tail0x0042269F (separate skip row); exact receiver constructed in0x00417978 before PUSH callback at0x00417AC7 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004226A5: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004321D8; fall through shared string-destructor IAT tail0x004226AA (separate skip row); exact receiver constructed in0x00417978 before PUSH callback at0x00417A67 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004226B0: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004321F4; fall through shared string-destructor IAT tail0x004226B5 (separate skip row); exact receiver constructed in0x00417978 before PUSH callback at0x00417A07 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004226BB: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432210; fall through shared string-destructor IAT tail0x004226C0 (separate skip row); exact receiver constructed in0x00417978 before PUSH callback at0x004179A7 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004226E6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432234; fall through shared string-destructor IAT tail0x004226EB (separate skip row); exact receiver constructed in0x00417EBF before PUSH callback at0x00417EEC and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004226FB: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432254; fall through shared string-destructor IAT tail0x00422700 (separate skip row); exact receiver constructed in0x00418068 before PUSH callback at0x00418095 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422710: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432274; fall through shared string-destructor IAT tail0x00422715 (separate skip row); exact receiver constructed in0x004181C1 before PUSH callback at0x00418228 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422726: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432298; fall through shared string-destructor IAT tail0x0042272B (separate skip row); exact receiver constructed in0x00418372 before PUSH callback at0x00418401 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422731: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004322B4; fall through shared string-destructor IAT tail0x00422736 (separate skip row); exact receiver constructed in0x00418372 before PUSH callback at0x004183A1 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422746: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004322D8; fall through shared string-destructor IAT tail0x0042274B (separate skip row); exact receiver constructed in0x00418574 before PUSH callback at0x00418603 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422751: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004322F4; fall through shared string-destructor IAT tail0x00422756 (separate skip row); exact receiver constructed in0x00418574 before PUSH callback at0x004185A3 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422766: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432314; fall through shared string-destructor IAT tail0x0042276B (separate skip row); exact receiver constructed in0x00418785 before PUSH callback at0x00418814 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422771: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432330; fall through shared string-destructor IAT tail0x00422776 (separate skip row); exact receiver constructed in0x00418785 before PUSH callback at0x004187B4 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422786: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432350; fall through shared string-destructor IAT tail0x0042278B (separate skip row); exact receiver constructed in0x0041895E before PUSH callback at0x004189ED and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422791: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043236C; fall through shared string-destructor IAT tail0x00422796 (separate skip row); exact receiver constructed in0x0041895E before PUSH callback at0x0041898D and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004227A6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043238C; fall through shared string-destructor IAT tail0x004227AB (separate skip row); exact receiver constructed in0x00418B37 before PUSH callback at0x00418BC6 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004227B1: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004323A8; fall through shared string-destructor IAT tail0x004227B6 (separate skip row); exact receiver constructed in0x00418B37 before PUSH callback at0x00418B66 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004227C6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004323C8; fall through shared string-destructor IAT tail0x004227CB (separate skip row); exact receiver constructed in0x00418D10 before PUSH callback at0x00418D9F and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004227D1: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004323E4; fall through shared string-destructor IAT tail0x004227D6 (separate skip row); exact receiver constructed in0x00418D10 before PUSH callback at0x00418D3F and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004227E6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432404; fall through shared string-destructor IAT tail0x004227EB (separate skip row); exact receiver constructed in0x00418EE9 before PUSH callback at0x00418F78 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004227F1: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432420; fall through shared string-destructor IAT tail0x004227F6 (separate skip row); exact receiver constructed in0x00418EE9 before PUSH callback at0x00418F18 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422806: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432440; fall through shared string-destructor IAT tail0x0042280B (separate skip row); exact receiver constructed in0x004190CD before PUSH callback at0x0041915C and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422811: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043245C; fall through shared string-destructor IAT tail0x00422816 (separate skip row); exact receiver constructed in0x004190CD before PUSH callback at0x004190FC and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422826: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043247C; fall through shared string-destructor IAT tail0x0042282B (separate skip row); exact receiver constructed in0x004192B1 before PUSH callback at0x00419340 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422831: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432498; fall through shared string-destructor IAT tail0x00422836 (separate skip row); exact receiver constructed in0x004192B1 before PUSH callback at0x004192E0 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422846: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004324B8; fall through shared string-destructor IAT tail0x0042284B (separate skip row); exact receiver constructed in0x00419495 before PUSH callback at0x00419524 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422851: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004324D4; fall through shared string-destructor IAT tail0x00422856 (separate skip row); exact receiver constructed in0x00419495 before PUSH callback at0x004194C4 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422866: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004324F4; fall through shared string-destructor IAT tail0x0042286B (separate skip row); exact receiver constructed in0x004196D5 before PUSH callback at0x00419764 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422871: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432510; fall through shared string-destructor IAT tail0x00422876 (separate skip row); exact receiver constructed in0x004196D5 before PUSH callback at0x00419704 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422886: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432530; fall through shared string-destructor IAT tail0x0042288B (separate skip row); exact receiver constructed in0x00419825 before PUSH callback at0x00419852 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004228D2: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432560; fall through shared string-destructor IAT tail0x004228D7 (separate skip row); exact receiver constructed in0x00419EAA before PUSH callback at0x00419F39 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004228DD: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043257C; fall through shared string-destructor IAT tail0x004228E2 (separate skip row); exact receiver constructed in0x00419EAA before PUSH callback at0x00419ED9 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004228F3: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004325A0; fall through shared string-destructor IAT tail0x004228F8 (separate skip row); exact receiver constructed in0x0041A18A before PUSH callback at0x0041A1B9 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422909: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004325C4; fall through shared string-destructor IAT tail0x0042290E (separate skip row); exact receiver constructed in0x0041A39A before PUSH callback at0x0041A3C9 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x0042291F: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004325E8; fall through shared string-destructor IAT tail0x00422924 (separate skip row); exact receiver constructed in0x0041A5AA before PUSH callback at0x0041A5D9 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422935: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043260C; fall through shared string-destructor IAT tail0x0042293A (separate skip row); exact receiver constructed in0x0041A7E9 before PUSH callback at0x0041A818 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x0042294B: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043262C; fall through shared string-destructor IAT tail0x00422950 (separate skip row); exact receiver constructed in0x0041A9E3 before PUSH callback at0x0041AA10 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422960: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043264C; fall through shared string-destructor IAT tail0x00422965 (separate skip row); exact receiver constructed in0x0041AB93 before PUSH callback at0x0041ABC0 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422976: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043266C; fall through shared string-destructor IAT tail0x0042297B (separate skip row); exact receiver constructed in0x0041AD62 before PUSH callback at0x0041AD8F and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x0042298C: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x0043268C; fall through shared string-destructor IAT tail0x00422991 (separate skip row); exact receiver constructed in0x0041AED8 before PUSH callback at0x0041AF05 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004229A2: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004326AC; fall through shared string-destructor IAT tail0x004229A7 (separate skip row); exact receiver constructed in0x0041B0AD before PUSH callback at0x0041B0DA and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004229CE: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004326E4; fall through shared string-destructor IAT tail0x004229D3 (separate skip row); exact receiver constructed in0x0041B615 before PUSH callback at0x0041B642 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004229E4: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432704; fall through shared string-destructor IAT tail0x004229E9 (separate skip row); exact receiver constructed in0x0041B73A before PUSH callback at0x0041B767 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x004229FA: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432724; fall through shared string-destructor IAT tail0x004229FF (separate skip row); exact receiver constructed in0x0041B85F before PUSH callback at0x0041B88C and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422AD6: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432810; fall through shared string-destructor IAT tail0x00422ADB (separate skip row); exact receiver constructed in0x0041D9C9 before PUSH callback at0x0041D9F6 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422AEC: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432834; fall through shared string-destructor IAT tail0x00422AF1 (separate skip row); exact receiver constructed in0x0041DBA0 before PUSH callback at0x0041DC2F and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422AF7: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432850; fall through shared string-destructor IAT tail0x00422AFC (separate skip row); exact receiver constructed in0x0041DBA0 before PUSH callback at0x0041DBCF and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422B0D: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432870; fall through shared string-destructor IAT tail0x00422B12 (separate skip row); exact receiver constructed in0x0041DD6B before PUSH callback at0x0041DD98 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422B23: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432890; fall through shared string-destructor IAT tail0x00422B28 (separate skip row); exact receiver constructed in0x0041DEA3 before PUSH callback at0x0041DED0 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422B39: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004328B0; fall through shared string-destructor IAT tail0x00422B3E (separate skip row); exact receiver constructed in0x0041E009 before PUSH callback at0x0041E098 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422B44: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004328CC; fall through shared string-destructor IAT tail0x00422B49 (separate skip row); exact receiver constructed in0x0041E009 before PUSH callback at0x0041E038 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422B5A: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x004328EC; fall through shared string-destructor IAT tail0x00422B5F (separate skip row); exact receiver constructed in0x0041E237 before PUSH callback at0x0041E2C6 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00422B65: (5, "generated", "global-destructor", "global string destructor callback; MOV ECX,0x00432908; fall through shared string-destructor IAT tail0x00422B6A (separate skip row); exact receiver constructed in0x0041E237 before PUSH callback at0x0041E266 and CALL atexit0x00420E7F. Original body range is5 bytes, shared tail6 bytes."),
            0x00401000: (82, "library", "stl", "logic_error constructor; exception default import then string +0xC copy; table 0x00423848"),
            0x00401060: (83, "library", "stl", "logic_error destructor; string +0xC then exception destructor imports; table 0x00423848"),
            0x004010C0: (14, "library", "stl", "logic_error::what; capacity +0x24 <16 selects inline +0x10 else heap; exact instruction pair DLL 0x100010C0"),
            0x00401130: (11, "library", "stl", "length_error destructor; table 0x00423850 then tail jump logic_error destructor 0x00401060"),
            0x00401140: (38, "library", "crt", "vector constructor iterator; negative count exits; callback thiscall per element and byte-stride increment; ret 0x10"),
            0x00402240: (25, "library", "stl", "istream sentry base destructor; nullable adjusted streambuf mutex unlock; exact instruction pair DLL 0x10001810"),
            0x00402DF0: (42, "library", "stl", "vector<byte> tidy; delete first then zero pointer triple; exact instruction pair DLL 0x10005130"),
            0x004102A0: (58, "library", "stl", "deque<string>::pop_front; destroy front string, wrap offset, decrement size; exact instruction pair DLL 0x10004C20"),
            0x004104F0: (126, "library", "stl", "deque<string> tidy; destroy all strings, free blocks/map; exact instruction pair DLL 0x10004CB0"),
            0x004214F9: (10, "generated", "eh-handler", "FuncInfo 0x00428BC0 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A74"),
            0x0042150E: (10, "generated", "eh-handler", "FuncInfo 0x00428BE4 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A78"),
            0x0042152D: (10, "generated", "eh-handler", "FuncInfo 0x00428C10 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A7C"),
            0x00421566: (10, "generated", "eh-handler", "FuncInfo 0x00428C4C (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A80"),
            0x00421612: (10, "generated", "eh-handler", "FuncInfo 0x00428CD0 (EH3, 13 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A84"),
            0x0042164E: (10, "generated", "eh-handler", "FuncInfo 0x00428D14 (EH3, 5 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A88"),
            0x00421675: (10, "generated", "eh-handler", "FuncInfo 0x00428D48 (EH3, 3 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A8C"),
            0x00421692: (10, "generated", "eh-handler", "FuncInfo 0x00428DE8 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A90"),
            0x004216A9: (10, "generated", "eh-handler", "FuncInfo 0x00428B9C (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A94"),
            0x004216C9: (10, "generated", "eh-handler", "FuncInfo 0x00428E44 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A98"),
            0x00421703: (10, "generated", "eh-handler", "FuncInfo 0x00428E70 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428A9C"),
            0x00421718: (10, "generated", "eh-handler", "FuncInfo 0x00428E94 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AA0"),
            0x00421741: (10, "generated", "eh-handler", "FuncInfo 0x00428EF4 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AA4"),
            0x00421760: (10, "generated", "eh-handler", "FuncInfo 0x00428F54 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AA8"),
            0x00421773: (10, "generated", "eh-handler", "FuncInfo 0x00428F78 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AAC"),
            0x00421786: (10, "generated", "eh-handler", "FuncInfo 0x00428F9C (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AB0"),
            0x00421799: (10, "generated", "eh-handler", "FuncInfo 0x00428FC0 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AB4"),
            0x004217D7: (10, "generated", "eh-handler", "FuncInfo 0x00429068 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AB8"),
            0x004217ED: (10, "generated", "eh-handler", "FuncInfo 0x00428FE4 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428ABC"),
            0x00421803: (10, "generated", "eh-handler", "FuncInfo 0x00429008 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AC0"),
            0x00421815: (10, "generated", "eh-handler", "FuncInfo 0x0042902C (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AC4"),
            0x0042182B: (10, "generated", "eh-handler", "FuncInfo 0x0042908C (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AC8"),
            0x004218D2: (10, "generated", "eh-handler", "FuncInfo 0x00429120 (EH3, 15 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428ACC"),
            0x004218EE: (10, "generated", "eh-handler", "FuncInfo 0x0042914C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AD0"),
            0x0042190A: (10, "generated", "eh-handler", "FuncInfo 0x00429178 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AD4"),
            0x00421977: (10, "generated", "eh-handler", "FuncInfo 0x004291E4 (EH3, 10 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AD8"),
            0x004219BC: (10, "generated", "eh-handler", "FuncInfo 0x00429230 (EH3, 6 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428ADC"),
            0x004219CE: (10, "generated", "eh-handler", "FuncInfo 0x00429254 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AE0"),
            0x004219E0: (10, "generated", "eh-handler", "FuncInfo 0x00429278 (EH3, 1 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AE4"),
            0x004219F0: (10, "generated", "eh-handler", "FuncInfo 0x00429304 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AE8"),
            0x00421A00: (10, "generated", "eh-handler", "FuncInfo 0x00429354 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AEC"),
            0x00421A10: (10, "generated", "eh-handler", "FuncInfo 0x004293A4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AF0"),
            0x00421A20: (10, "generated", "eh-handler", "FuncInfo 0x004293F4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AF4"),
            0x00421A30: (10, "generated", "eh-handler", "FuncInfo 0x00429444 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AF8"),
            0x00421A40: (10, "generated", "eh-handler", "FuncInfo 0x00429494 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428AFC"),
            0x00421A50: (10, "generated", "eh-handler", "FuncInfo 0x004294E4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B00"),
            0x00421A60: (10, "generated", "eh-handler", "FuncInfo 0x00429534 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B04"),
            0x00421A70: (10, "generated", "eh-handler", "FuncInfo 0x00429584 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B08"),
            0x00421A80: (10, "generated", "eh-handler", "FuncInfo 0x004295D4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B0C"),
            0x00421A90: (10, "generated", "eh-handler", "FuncInfo 0x00429624 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B10"),
            0x00421AA0: (10, "generated", "eh-handler", "FuncInfo 0x00429674 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B14"),
            0x00421AB0: (10, "generated", "eh-handler", "FuncInfo 0x004296C4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B18"),
            0x00421AC0: (10, "generated", "eh-handler", "FuncInfo 0x00429714 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B1C"),
            0x00421AD0: (10, "generated", "eh-handler", "FuncInfo 0x00429764 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B20"),
            0x00421AE0: (10, "generated", "eh-handler", "FuncInfo 0x004297B4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B24"),
            0x00421AF0: (10, "generated", "eh-handler", "FuncInfo 0x00429804 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B28"),
            0x00421B00: (10, "generated", "eh-handler", "FuncInfo 0x00429854 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B2C"),
            0x00421B10: (10, "generated", "eh-handler", "FuncInfo 0x004298A4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B30"),
            0x00421B20: (10, "generated", "eh-handler", "FuncInfo 0x004298F4 (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B34"),
            0x00421B30: (10, "generated", "eh-handler", "FuncInfo 0x00429978 (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B38"),
            0x00421B40: (10, "generated", "eh-handler", "FuncInfo 0x004299FC (EH3, 4 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B3C"),
            0x00421B50: (10, "generated", "eh-handler", "FuncInfo 0x00429A4C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B40"),
            0x00421B60: (10, "generated", "eh-handler", "FuncInfo 0x00429A9C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B44"),
            0x00421B70: (10, "generated", "eh-handler", "FuncInfo 0x00429AEC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B48"),
            0x00421B80: (10, "generated", "eh-handler", "FuncInfo 0x00429B3C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B4C"),
            0x00421B90: (10, "generated", "eh-handler", "FuncInfo 0x00429B8C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B50"),
            0x00421BA0: (10, "generated", "eh-handler", "FuncInfo 0x00429BDC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B54"),
            0x00421BB0: (10, "generated", "eh-handler", "FuncInfo 0x00429C2C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B58"),
            0x00421BC0: (10, "generated", "eh-handler", "FuncInfo 0x00429C7C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B5C"),
            0x00421BD0: (10, "generated", "eh-handler", "FuncInfo 0x00429CCC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B60"),
            0x00421BE0: (10, "generated", "eh-handler", "FuncInfo 0x00429D1C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B64"),
            0x00421BF0: (10, "generated", "eh-handler", "FuncInfo 0x00429D6C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B68"),
            0x00421C00: (10, "generated", "eh-handler", "FuncInfo 0x00429DBC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B6C"),
            0x00421C10: (10, "generated", "eh-handler", "FuncInfo 0x00429E0C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B70"),
            0x00421C20: (10, "generated", "eh-handler", "FuncInfo 0x00429E5C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B74"),
            0x00421C30: (10, "generated", "eh-handler", "FuncInfo 0x00429EAC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B78"),
            0x00421C40: (10, "generated", "eh-handler", "FuncInfo 0x00429EFC (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B7C"),
            0x00421C50: (10, "generated", "eh-handler", "FuncInfo 0x00429F4C (EH3, 2 states); MOV EAX then __CxxFrameHandler jump via 0x00420DAA; SafeSEH slot 0x00428B80"),
        }),
    "TextureAtlasBuilder.dll": (
        "23f3f1366477003b8a7d40356871985a20cf03b46d2972efc508fa0073e094a8", {
            0x100018E0: (194, "library", "stl", "use_facet<ctype<char>>; locale id/lock, _Getfacet, _Getcat, bad_cast, facet registration imports"),
            0x100019B0: (60, "library", "stl", "operator+(char const*,string); string construction, +=, result copy and temporary destruction imports"),
            0x100019F0: (60, "library", "stl", "operator+(string,char const*); string copy, +=, result copy and temporary destruction imports"),
            0x10001A30: (86, "library", "stl", "ostream sentry constructor; streambuf lock, tied-stream flush, stream-state Boolean"),
            0x10001A90: (314, "library", "stl", "operator>>(istream,string); _Ipfx, use_facet 0x100018E0, width, whitespace, sgetc/snextc and append"),
            0x10001BCA: (38, "library", "stl", "string extraction catch; FuncInfo 0x10033868 catch table; ios_base::clear(badbit,true)"),
            0x10001BF3: (109, "library", "stl", "0x10001A90 continuation; reset width, merge eof/fail state, unlock and restore exception chain"),
            0x10001C60: (364, "library", "stl", "operator<<(ostream,string); sentry 0x10001A30, adjustment/fill, character output and width reset"),
            0x10001DCC: (38, "library", "stl", "string insertion catch; FuncInfo 0x100338B8 catch table; ios_base::clear(badbit,true)"),
            0x10001DF5: (104, "library", "stl", "0x10001C60 continuation; state merge, uncaught_exception/_Osfx, unlock and exception-chain restore"),
            0x10001E60: (56, "generated", "scalar-deleting-destructor", "Node; children +0x10 then +0x14, recursive delete, flag bit 0 frees this via 0x10008CB0"),
            0x10002170: (27, "library", "stl", "logic_error destructor; string +0x0C then imported exception destructor; throw descriptor 0x1003391C"),
            0x10002190: (14, "library", "stl", "logic_error::what; vtables 0x1001B34C/0x1001B354; string +0x0C small/heap c_str selection"),
            0x100021A0: (51, "library", "stl", "logic_error deleting destructor; vtable 0x1001B34C, string/exception destruction then flag-controlled delete"),
            0x10002220: (9, "generated", "implicit-default-constructor", "export ??0ITextureAtlasConfiguration; only stores vtable 0x1001B360 and returns this"),
            0x10002230: (11, "generated", "implicit-copy-constructor", "export ??0ITextureAtlasConfiguration const&; only stores vtable 0x1001B360; ret 4"),
            0x10002250: (9, "generated", "implicit-default-constructor", "export ??0ITextureAtlas; only stores vtable 0x1001B3A0 and returns this"),
            0x10002260: (11, "generated", "implicit-copy-constructor", "export ??0ITextureAtlas const&; only stores vtable 0x1001B3A0; ret 4"),
            0x10002270: (5, "generated", "implicit-copy-assignment", "both exported interface assignments fold here; returns this, ret 4, no data members"),
            0x10002E10: (31, "library", "stl", "vector<TextureInfo>::size; null first or (last-first)/0x6C"),
            0x10002E30: (31, "library", "stl", "vector<Group>::size; null first or (last-first)/0x64"),
            0x10002E50: (70, "library", "stl", "vector length-error throw; vector<T> too long literal 0x1001B3B8; length_error throw record 0x1003391C"),
            0x10002EA0: (91, "generated", "implicit-copy-constructor", "TextureInfo; copies strings +0/+0x1C/+0x48, rectangle +0x38, border +0x64, mips +0x68"),
            0x10002F00: (44, "library", "stl", "logic_error copy constructor; imported exception copy then string +0x0C, table 0x1001B34C"),
            0x10002F30: (91, "generated", "implicit-copy-assignment", "TextureInfo; three string assignments and every rectangle/border/mip member copied"),
            0x10002F90: (136, "library", "stl", "copy<TextureInfo*>; forward 0x6C-stride member assignments, returns advanced destination"),
            0x10003020: (138, "library", "stl", "copy_backward<TextureInfo*>; reverse 0x6C-stride member assignments"),
            0x100030B0: (89, "library", "stl", "swap<TextureInfo>; copy construct 0x10002EA0, two assignments 0x10002F30, destroy temporary strings"),
            0x10003170: (50, "library", "stl", "length_error copy constructor; exception/string copies, tables 0x1001B34C then 0x1001B354"),
            0x100031B0: (116, "library", "stl", "fill<TextureInfo*>; forward range, assign same record at stride 0x6C"),
            0x10003230: (23, "library", "stl", "allocator<TextureInfo>::construct; null check then placement copy 0x10002EA0"),
            0x10003250: (78, "library", "stl", "get_temporary_buffer<TextureInfo>; nothrow allocation count*0x6C, halve count on refusal, return pointer/count"),
            0x10003430: (578, "library", "stl", "rotate random-access TextureInfo; Euclidean GCD cycles, wrap at last, copy saved element, destroy temporary"),
            0x10003680: (153, "library", "stl", "copy iterator/raw-pointer overload; forward 0x6C assignments, materializes result iterator"),
            0x10003720: (153, "library", "stl", "copy iterator overload; forward 0x6C assignments, hidden result iterator, ret 0x10"),
            0x100037C0: (156, "library", "stl", "copy_backward iterator/raw-pointer overload; decrement by 0x6C, hidden result iterator"),
            0x10003860: (155, "library", "stl", "copy_backward iterator overload; decrement by 0x6C, hidden result iterator, ret 0x10"),
            0x10003900: (93, "library", "stl", "vector<TextureInfo> allocation; zero pointer triple, max_size 0x25ED097, allocate count*0x6C"),
            0x10003960: (38, "library", "stl", "allocator<TextureInfo>::destroy; stack object argument, destroys strings +0x48/+0x1C/+0"),
            0x10003990: (64, "library", "stl", "temporary-buffer iterator destructor; destroys constructed 0x6C records, frees owned buffer"),
            0x100039D0: (110, "library", "stl", "uninitialized_copy<TextureInfo>; allocator construct 0x10003230, 0x6C source/destination increments, catch 0x10003A3E"),
            0x10003A3E: (39, "library", "stl", "0x100039D0 catch; destroys constructed prefix via 0x10003960, rethrows via _CxxThrowException(0,0)"),
            0x10003A70: (112, "library", "stl", "uninitialized_copy iterator overload; allocator construct, 0x6C increments, catch 0x10003AE0"),
            0x10003AE0: (40, "library", "stl", "0x10003A70 catch; destroys constructed prefix then rethrows"),
            0x10003DB0: (278, "library", "stl", "copy to temporary-buffer iterator; assign constructed slots or placement-copy fresh slots, advance high-water mark, dispose value-argument buffer"),
            0x10003ED0: (319, "library", "stl", "lower_bound<TextureInfo>; binary halving, comparator(mid,value), by-value copies and hidden iterator result"),
            0x10004010: (321, "library", "stl", "upper_bound<TextureInfo>; binary halving, comparator(value,mid), by-value copies and hidden iterator result"),
            0x10004160: (54, "library", "stl", "destroy TextureInfo range; reverse member destruction per record, forward stride 0x6C"),
            0x100041A0: (109, "library", "stl", "uninitialized_fill_n<TextureInfo>; allocator construct, counted 0x6C loop, catch 0x1000420D"),
            0x1000420D: (43, "library", "stl", "0x100041A0 catch; destroys initialized prefix and rethrows"),
            0x10004E70: (481, "library", "stl", "insertion sort for by-value predicate; compare first/predecessors and rotate 0x10003430 to insertion point"),
            0x10005060: (64, "library", "stl", "temporary-buffer iterator copy constructor; zero owned pointers, copy range through 0x10003DB0, destroy value argument"),
            0x100050A0: (333, "library", "stl", "merge forward raw/iterator ranges to raw destination; comparator, assignments and two copy tails"),
            0x100051F0: (597, "library", "stl", "merge_backward; reverse comparison/copy, restore unused input cursor, copy_backward tails"),
            0x10005450: (345, "library", "stl", "buffered rotate; buffer left or right half when it fits, otherwise GCD rotate; copy/copy_backward tails"),
            0x100055B0: (581, "library", "stl", "merge into temporary-buffer iterator; assign or construct slots, update high-water mark, copy both tails"),
            0x10005800: (332, "library", "stl", "merge iterator/raw ranges to raw output; comparator and two forward-copy tails"),
            0x10005950: (27, "library", "stl", "vector<TextureInfo> uninitialized-copy forwarding overload; calls 0x100039D0"),
            0x10005970: (29, "library", "stl", "vector<TextureInfo> iterator uninitialized-copy forwarding overload; calls 0x10003A70"),
            0x10005A20: (550, "library", "stl", "buffered inplace merge; fit tests, lower/upper bounds, buffered rotation, recursive smaller ranges, two-element swap"),
            0x10005C50: (409, "library", "stl", "merge sort loop to temporary buffer; doubled run lengths, paired merge 0x100055B0 and remainder copy"),
            0x10005DF0: (174, "library", "stl", "merge sort loop back to raw range; doubled runs, merge 0x10005800 and remainder copy"),
            0x10005EA0: (23, "library", "stl", "vector<TextureInfo> destroy-range wrapper; calls 0x10004160"),
            0x10005EC0: (53, "library", "stl", "uninitialized_fill_n iterator wrapper; 0x100041A0 then return first+count*0x6C"),
            0x10005F00: (768, "library", "stl", "vector<TextureInfo> fill insertion; alias copy, max_size, 1.5x growth, reallocation and both in-place tail branches"),
            0x100060EA: (43, "library", "stl", "0x10005F00 reallocation catch; destroy initialized range, free new block, rethrow"),
            0x100061B0: (54, "library", "stl", "0x10005F00 in-place catch; destroy constructed shifted tail and rethrow"),
            0x10006270: (151, "library", "stl", "vector<TextureInfo> copy constructor; allocate source size, uninitialized copy, store end, catch 0x10006307"),
            0x10006307: (17, "library", "stl", "vector copy catch; tidy 0x10006580 then rethrow"),
            0x100064D0: (173, "library", "stl", "buffered merge sort; insertion-sort 32-element chunks (0xD80 bytes), alternate merge loops and double run width"),
            0x10006580: (65, "library", "stl", "vector<TextureInfo> tidy; destroy range, free first, zero pointer triple"),
            0x100065D0: (117, "library", "stl", "vector<TextureInfo>::insert single; preserve position index, fill-insert one via 0x10005F00, return relocated iterator"),
            0x10006650: (96, "generated", "implicit-copy-constructor", "Group; name copy, vector copy 0x10006270, format copy, seven trailing integers"),
            0x100066B0: (382, "library", "stl", "vector<TextureInfo>::operator=; self/empty tests, copy-and-destroy, capacity reuse or reallocate"),
            0x10006960: (185, "library", "stl", "stable_sort helper; <=32 insertion sort, split halves, buffered sort or recursion, buffered inplace merge"),
            0x10006A90: (87, "generated", "implicit-destructor", "Group; format, vector<TextureInfo> contents/storage, name destruction; no additional user operations"),
            0x10006AF0: (131, "library", "stl", "vector<TextureInfo>::push_back; capacity fast path uninitialized_fill_n(1), otherwise insert at end"),
            0x10006B80: (96, "generated", "implicit-copy-assignment", "Group; name assignment, vector assignment 0x100066B0, format assignment, seven trailing integers"),
            0x10006BE0: (125, "library", "stl", "copy_backward<Group*>; 0x64-stride reverse member assignment, returns destination"),
            0x10006C60: (23, "library", "stl", "allocator<Group>::construct; null check then placement copy 0x10006650"),
            0x10006C80: (116, "library", "stl", "fill<Group*>; repeated member assignment at stride 0x64"),
            0x10006D00: (110, "library", "stl", "uninitialized_copy<Group>; construct 0x10006C60, 0x64 increments, catch 0x10006D6E"),
            0x10006D6E: (33, "library", "stl", "Group uninitialized-copy catch; destroy prefix via 0x10006A90 then rethrow"),
            0x10006D90: (148, "library", "stl", "destroy Group range; format, nested TextureInfo vector, name; forward stride 0x64"),
            0x10006E30: (109, "library", "stl", "uninitialized_fill_n<Group>; count loop calls allocator construct, catch 0x10006E9D"),
            0x10006E9D: (33, "library", "stl", "Group uninitialized-fill catch; destroy initialized prefix then rethrow"),
            0x10006EC0: (27, "library", "stl", "vector<Group> uninitialized-copy forwarding overload; calls 0x10006D00"),
            0x10006EE0: (23, "library", "stl", "vector<Group> destroy-range wrapper; calls 0x10006D90"),
            0x10006F00: (44, "library", "stl", "Group uninitialized-fill iterator wrapper; calls 0x10006E30, returns first+count*0x64"),
            0x10006F30: (729, "library", "stl", "vector<Group> fill insertion; alias copy, max_size 0x28F5C28, 1.5x growth and both in-place tail cases"),
            0x100070FC: (37, "library", "stl", "Group fill-insert reallocation catch; destroy prefix, free block, rethrow"),
            0x100071B9: (42, "library", "stl", "Group fill-insert in-place catch; destroy shifted tail then rethrow"),
            0x10007260: (108, "library", "stl", "vector<Group>::insert single; preserve index, fill-insert one, return relocated iterator"),
            0x10007310: (131, "library", "stl", "vector<Group>::push_back; capacity fast path constructs one, otherwise inserts at end"),
            0x100081C0: (85, "library", "stl", "vector<Group>::erase; shift trailing groups with 0x10006B80, destroy last via 0x10006D90, decrement end; caller 0x100081A0"),
            0x10008D85: (52, "library", "crt", "nothrow operator new; allocation 0x10008C70 in try, catch 0x10008DB9 returns null; VS2003 FID agrees"),
            0x10008DB9: (10, "library", "crt", "nothrow new catch; clear result slot, return continuation 0x10008DA7; FuncInfo 0x10033C48"),
            0x1000900B: (24, "library", "crt", "EH vector-destructor iterator exception arm; conditional __ArrayUnwind 0x10008F65 with four forwarded arguments"),
            0x100090EC: (31, "library", "crt", "_EH_prolog; installs FS exception chain, establishes EBP, preserves return address; called by nothrow new"),
            0x1000918E: (61, "library", "crt", "RTC termination table walk; __CRT_INIT registers via atexit at 0x10008E17; empty table bounds 0x100337DC"),
            0x1001AEF0: (10, "generated", "eh-handler", "FuncInfo 0x10033868; __CxxFrameHandler jump; string extraction frame"),
            0x1001AF00: (10, "generated", "eh-handler", "FuncInfo 0x100338B8; __CxxFrameHandler jump; string insertion frame"),
            0x1001AF10: (10, "generated", "eh-handler", "FuncInfo 0x10033960; __CxxFrameHandler jump; uninitialized-copy frame"),
            0x1001AF20: (10, "generated", "eh-handler", "FuncInfo 0x100339B0; __CxxFrameHandler jump; iterator uninitialized-copy frame"),
            0x1001AF30: (10, "generated", "eh-handler", "FuncInfo 0x10033A00; __CxxFrameHandler jump; uninitialized-fill frame"),
            0x1001AF40: (10, "generated", "eh-handler", "FuncInfo 0x10033A84; __CxxFrameHandler jump; TextureInfo vector insertion frame"),
            0x1001AF50: (10, "generated", "eh-handler", "FuncInfo 0x10033AD4; __CxxFrameHandler jump; TextureInfo vector copy frame"),
            0x1001AF60: (10, "generated", "eh-handler", "FuncInfo 0x10033B24; __CxxFrameHandler jump; Group uninitialized-copy frame"),
            0x1001AF70: (10, "generated", "eh-handler", "FuncInfo 0x10033B74; __CxxFrameHandler jump; Group uninitialized-fill frame"),
            0x1001AF80: (10, "generated", "eh-handler", "FuncInfo 0x10033BF8; __CxxFrameHandler jump; Group vector insertion frame"),
            0x1001AF8A: (10, "generated", "eh-handler", "FuncInfo 0x10033C48; __CxxFrameHandler jump; nothrow new frame"),
        }),
    "Memory.dll": (
        "6940da10520c59ba857144efc0541f399d2c1f659ea8e2abd5fcde0fb670689f", {
            0x10004260: (10, "generated", "eh-handler", "FuncInfo 0x100059AC; __CxxFrameHandler via 0x10003EAC; frame registration 0x10003555 and SafeSEH 0x10005944"),
            0x10004270: (10, "generated", "eh-handler", "FuncInfo 0x100059FC; __CxxFrameHandler via 0x10003EAC; frame registration 0x100035E5 and SafeSEH 0x10005948"),
        }),
}


def reviewed_evidence(image, pe, functions, ranges):
    """Return only exact, hash-bound reviewed entries present in this function set."""
    table = REVIEWED_BODIES.get(image)
    if table is None or hashlib.sha256(pe.data).hexdigest() != table[0]:
        return {}, {}
    libraries, generated = {}, {}
    for addr, (size, status, family, detail) in table[1].items():
        if addr not in functions:
            continue
        rs = ranges.get((image, addr), ())
        if functions[addr]["size"] != size or sum(n for _, n in rs) != size:
            raise ValueError("reviewed body size/ranges mismatch: %s 0x%08X" % (image, addr))
        evidence = "%s:reviewed-body:0x%08X; %s; sha256 %s" % (family, addr, detail, table[0])
        if status == "library":
            libraries[(image, addr)] = family, evidence
        elif status == "generated":
            generated[(image, addr)] = evidence
        else:
            raise ValueError("invalid reviewed body status: " + status)
    return libraries, generated


def comparison_digest(ties, rows):
    fields = ("image", "address", "size", "status", "library", "evidence")
    data = dict(ties=[[str(r[k]) for k in TIE_COLS] for r in sorted(ties, key=lambda r: (r["image"], r["address"]))],
                classified=[[str(r[k]) for k in fields] for r in sorted(rows, key=lambda r: (r["image"], r["address"]))
                            if r["status"] in ("library", "generated")])
    return hashlib.sha256(json.dumps(data, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def addresses(text, rel, funcs):
    """Image-disambiguated function entries in attached comments, in source order."""
    result = []
    for m in rl.ADDR_RE.finditer(text):
        before = text[:m.start()]
        if (not m.group(1) and len(m.group(2)) != 8
                or re.search(r"(?:[+\-]|\.\.|\bds:)\s*$", before, re.I)):
            continue
        tag = image_tag(before)
        image = (default_image(rel) if tag == "pe" else
                 "TextureAtlasBuilder.dll" if tag == "tab" else ALL_IMAGES.get(tag))
        value = int(m.group(2), 16)
        if image in funcs and value in funcs[image]:
            item = (image, value)
            if item not in result:
                result.append(item)
    return result


def library_name(f):
    """Only unambiguous library-specific names; generic/FID-conflict names stay open."""
    if f["name"] in CRT_NAMES:
        return "crt", "ghidra-runtime-name"
    if f["ns"].startswith("std::") or f["name"] in ("~_String_val<>", "_String_val<>",
                                                           "_Vector_iterator<>", "allocator<>"):
        return "stl", "ghidra-library-name"
    if f["ns"] in ("CStreamOnCString", "CPreviewView::PAGE_INFO", "CSimpleList"):
        return "mfc", "ghidra-library-name"
    return "", ""


def status(f, kind, d, stopping, library="", generated=""):
    if f["thunk"]:
        return "skip"
    if library:
        return "library"
    if generated:
        return "generated"
    if d is None:
        return "todo"
    if kind == "macro" or (kind == "decl" and mc.TAG in d["comment"]):
        return "stop"
    if kind == "decl":
        return "todo"
    if (id(d) in stopping or mc.TAG in d.get("body", "")
            or kind == "citation" and (d["stops"] or mc.TAG in d["comment"])):
        return "stop"
    if rl.CHOSEN in d["comment"]:
        return "chosen"
    return "done"


class Image(PE):
    """PE32 exports, relocations and virtual section extents in addition to imports."""
    def section(self, va):
        return super().section(va) if isinstance(va, int) else None

    def __init__(self, path):
        super().__init__(path)
        d = self.data
        pe = struct.unpack_from("<I", d, 0x3c)[0]
        opt = pe + 24
        if struct.unpack_from("<H", d, pe + 4)[0] != 0x14c or struct.unpack_from("<H", d, opt)[0] != 0x10b:
            raise ValueError("expected original x86 PE32: " + str(path))
        section = opt + struct.unpack_from("<H", d, pe + 20)[0]
        self.extents = {}
        for i, (name, va, _, raw, raw_size) in enumerate(self.sections):
            virtual_size = struct.unpack_from("<I", d, section + i * 40 + 8)[0]
            self.extents[name] = (va, virtual_size, raw, raw_size)
        self.exports = collections.defaultdict(list)
        rva, size = struct.unpack_from("<II", d, opt + 96)
        if rva:
            o = self.off(self.base + rva)
            nfunc, nname, eat, names, ords = struct.unpack_from("<IIIII", d, o + 20)
            for i in range(nname):
                name = self.cstr(self.dword(self.base + names + 4 * i) + self.base, 4096)
                ordinal = struct.unpack_from("<H", d, self.off(self.base + ords) + 2 * i)[0]
                if ordinal >= nfunc:
                    raise ValueError("invalid export ordinal")
                target = self.dword(self.base + eat + ordinal * 4)
                if not rva <= target < rva + size:  # exclude forwarders
                    self.exports[self.base + target].append(name)
        self.relocations = []
        rva, size = struct.unpack_from("<II", d, opt + 96 + 5 * 8)
        if rva:
            o, end = self.off(self.base + rva), self.off(self.base + rva) + size
            while o + 8 <= end:
                page, block = struct.unpack_from("<II", d, o)
                if block < 8 or o + block > end:
                    raise ValueError("invalid relocation block")
                for i in range(o + 8, o + block, 2):
                    value = struct.unpack_from("<H", d, i)[0]
                    if value >> 12 == 3:
                        self.relocations.append(self.base + page + (value & 0xfff))
                o += block
        self.safe_seh = {}
        load = struct.unpack_from("<I", d, opt + 96 + 10 * 8)[0]
        if load:
            o = self.off(self.base + load)
            if struct.unpack_from("<I", d, o)[0] >= 72:
                table, count = struct.unpack_from("<II", d, o + 64)
                self.safe_seh = {self.base + self.dword(table + 4 * i): table + 4 * i
                                 for i in range(count)}


def discover(pe, ranges, listing, functions=None):
    """Strong entry evidence: callers, exports, exception/CRT callbacks and callable tables.

    Relocation pointers alone can be switch labels, so are not function-entry evidence.
    This deliberately leaves unreferenced code and unidentified tables unexplained.
    """
    covered = {a for start, size in ranges for a in range(start, start + size)}
    roots = collections.defaultdict(set)
    instructions = []
    for line in listing.splitlines():
        parsed = re.match(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{2}\s+)+\s*(.*)$", line)
        if parsed:
            instructions.append((int(parsed.group(1), 16), parsed.group(2)))
        m = re.match(r"^\s*([0-9a-f]+):.*\bcall\s+0x([0-9a-f]+)", line)
        if m:
            caller, target = (int(v, 16) for v in m.groups())
            if caller in covered and target not in covered and pe.section(target) == ".text":
                roots[target].add("direct-call:0x%08X" % caller)
    for target, names in pe.exports.items():
        if pe.section(target) == ".text" and target not in covered:
            roots[target].add("export:" + "|".join(names))
    for target, slot in pe.safe_seh.items():
        if target not in covered and pe.section(target) == ".text":
            roots[target].add("safe-seh:0x%08X" % slot)
        # MSVC x86 EH3 handlers load FuncInfo into eax before jumping to
        # __CxxFrameHandler. Its unwind-map actions are independent call targets.
        if not hasattr(pe, "off"):
            continue
        off = pe.off(target)
        if off is None or pe.data[off:off + 1] != b"\xb8":
            continue
        info = pe.dword(target + 1)
        if pe.section(info) not in (".rdata", ".data") or pe.dword(info) not in (0x19930520, 0x19930521, 0x19930522):
            continue
        count, table = pe.dword(info + 4), pe.dword(info + 8)
        if count > 4096 or (count and pe.section(table) not in (".rdata", ".data")):
            continue
        for i in range(count):
            action = pe.dword(table + 8 * i + 4)
            if action not in covered and pe.section(action) == ".text":
                roots[action].add("eh3-unwind:0x%08X" % (table + 8 * i + 4))
    known = functions or {}
    for addr, text in instructions:
        if addr not in covered:
            continue
        store = re.match(r"mov\s+dword ptr \[(?:eax|ebx|ecx|edx|esi|edi)(?:\s*\+\s*0x[0-9a-f]+)?\],\s+0x([0-9a-f]+)", text)
        if not store:
            continue
        table = int(store.group(1), 16)
        if pe.section(table) != ".rdata":
            continue
        slots = []
        for i in range(512):
            action = pe.dword(table + 4 * i)
            if action is None or pe.section(action) != ".text":
                break
            slots.append((table + 4 * i, action))
        # A stored table containing known entry points is callable-table evidence.
        # A pointer into the middle of any known body instead suggests a switch table.
        if (sum(action in known for _, action in slots) < 2
                or any(action in covered and action not in known for _, action in slots)):
            continue
        for slot, action in slots:
            if action not in covered:
                roots[action].add("stored-function-table:0x%08X@0x%08X" % (slot, addr))
    init = {addr for addr, f in known.items() if f["name"] in ("initterm", "_initterm")}
    at_exit = {addr for addr, f in known.items() if f["name"] in ("_atexit", "atexit", "__onexit")}
    for i, (addr, text) in enumerate(instructions):
        if addr not in covered:
            continue
        call = re.match(r"call\s+0x([0-9a-f]+)", text)
        if not call:
            continue
        target = int(call.group(1), 16)
        writes = []
        for prev, instruction in reversed(instructions[max(0, i - 6):i]):
            if addr - prev > 30 or re.match(r"(?:call|j\w+)\b", instruction):
                break
            m = re.match(r"(?:push|mov\s+dword ptr \[esp\],)\s+0x([0-9a-f]+)", instruction)
            if m:
                writes.append(int(m.group(1), 16))
        if target in init and len(writes) >= 2:
            start, end = writes[:2]
            if (0 <= end - start <= 65536 and (end - start) % 4 == 0
                    and pe.section(start) in (".rdata", ".data")):
                for slot in range(start, end, 4):
                    action = pe.dword(slot)
                    if action not in covered and pe.section(action) == ".text":
                        roots[action].add("crt-init-array:0x%08X" % slot)
        if target in at_exit and writes and writes[0] not in covered and pe.section(writes[0]) == ".text":
            roots[writes[0]].add("atexit-registration:0x%08X" % addr)
    va, size, raw, _ = pe.extents[".text"]
    for i in range(size - 5):
        # The absolute-indirect jump's operand must be an actual import slot.
        if va + i in covered or pe.data[raw + i:raw + i + 2] != b"\xff\x25":
            continue
        slot = struct.unpack_from("<I", pe.data, raw + i + 2)[0]
        if slot in pe.imports:
            roots[va + i].add("import-thunk:" + pe.imports[slot])
    return {a: ";".join(sorted(ev)) for a, ev in sorted(roots.items())}


def runtime_signatures(export, game):
    """Known Ghidra CRT bodies, read from the six permitted images, never stored here."""
    signatures = {}
    for image, sub in [item for group in IMAGES.values() for item in group]:
        path = Path(export) / sub / "functions.tsv"
        range_path = Path(export) / sub / "ranges.tsv"
        if not path.exists() or not range_path.exists():
            continue
        pe = Image(Path(game) / image)
        ranges = collections.defaultdict(list)
        for r in read_csv(range_path, "\t"):
            ranges[int(r["entry"], 16)].append((int(r["address"], 16), int(r["size"])))
        for addr, f in rl.load_functions(path).items():
            if (f["name"] not in CRT_NAMES or f["thunk"] or f["size"] < 16
                    or ranges[addr] != [(addr, f["size"])]):
                continue
            off = pe.off(addr)
            pattern = pe.data[off:off + f["size"]]
            signatures.setdefault(pattern, "%s:0x%08X:%s" % (image, addr, f["name"]))
    return signatures


def library_evidence(funcs, images, ranges, signatures):
    matches = {}
    # Three distinct DirectX error-name families distinguish the SDK's DxErr9 table.
    tokens = (b"D3DERR_INVALIDCALL\0", b"DDERR_ALREADYINITIALIZED\0", b"DSERR_BADFORMAT\0")
    for image, pe in images.items():
        if image == "BF2Audio.dll":
            matches.update(audio_libraries(pe, funcs[image], ranges))
        names = []
        for token in tokens:
            for _, va, _, raw, raw_size in pe.sections:
                off = pe.data.find(token, raw, raw + raw_size)
                if off >= 0:
                    names.append(va + off - raw)
        for addr, f in funcs[image].items():
            rs = ranges[(image, addr)]
            if rs == [(addr, f["size"])]:
                off = pe.off(addr)
                pattern = pe.data[off:off + f["size"]]
                if pattern in signatures and not library_name(f)[0]:
                    matches[(image, addr)] = ("crt", "byte-identical-runtime:" + signatures[pattern])
            referenced = set()
            for a, n in rs:
                off = pe.off(a)
                body = pe.data[off:off + n]
                for target in names:
                    # mov eax,<error-name>, with an attested relocation on the immediate.
                    start = body.find(b"\xb8" + struct.pack("<I", target))
                    if start >= 0 and a + start + 1 in pe.relocations:
                        referenced.add(target)
            if len(referenced) == 3:
                matches[(image, addr)] = ("dxerr9", "unique-error-name-table:" +
                                         "|".join("0x%08X" % a for a in sorted(referenced)))
    return matches


def audio_reviewed_helpers(pe, functions):
    """Exact 1.50 x86 helpers inspected with their imports, callers and tables.

    No interval/size-only classification: every entry below was inspected. The
    image fingerprint binds the instructions, RTTI and import identities; sizes
    bind the supplied inventory (some delete tails are absent from its ranges).
    Unknown short pointer/tag helpers are deliberately excluded. OpenAL template
    bodies correspond to the resolver macro and pointer resets in BfOpenAL.cpp.
    These are attribution rules, not engine-body fidelity claims.
    """
    expected = "f8f9ae26dc93c929745541ea587e978bb1122d0a093c212edbe81a3116303d28"
    if hashlib.sha256(pe.data).hexdigest() != expected:
        return {}, {}
    groups = (
        # Complete forward stride/count/callback loop, thiscall element construction,
        # stdcall RET 16; no engine state or element-specific operation. Inspected
        # BF2Audio.dll 10001050..10001079, including the nonpositive-count exit.
        ('generated', 'MSVC array constructor iterator',
         '10001050:42'),
        # std stream sentry base constructors
        ('library', 'std stream sentry base constructors',
         '100018E0:40 10001930:40 10001960:40 100019A0:40'),
        # std allocator deallocate instantiations
        ('library', 'std allocator deallocate instantiations',
         '100019F0:12 10001A10:12 10007D70:12 10007F60:12 10008080:12 10008100:12 '
         '10008180:12 10008200:12'),
        # std::use_facet<ctype<char>>
        ('library', 'std::use_facet<ctype<char>>',
         '10001A30:194'),
        # std::use_facet<ctype<wchar_t>>
        ('library', 'std::use_facet<ctype<wchar_t>>',
         '10001B00:194'),
        # std::operator+ string+string
        ('library', 'std::operator+ string+string',
         '10001BD0:60'),
        # std::operator+ char*+string
        ('library', 'std::operator+ char*+string',
         '10001C10:60'),
        # std::operator+ char+string
        ('library', 'std::operator+ char+string',
         '10001C50:62'),
        # std::operator+ string+char*
        ('library', 'std::operator+ string+char*',
         '10001C90:60'),
        # std::operator+ string+char
        ('library', 'std::operator+ string+char',
         '10001CD0:60'),
        # std::operator+ wstring+wstring
        ('library', 'std::operator+ wstring+wstring',
         '10001D10:60'),
        # std::operator+ wchar_t*+wstring
        ('library', 'std::operator+ wchar_t*+wstring',
         '10001D50:60'),
        # std::operator+ wchar_t+wstring
        ('library', 'std::operator+ wchar_t+wstring',
         '10001D90:62'),
        # std::operator+ wstring+wchar_t*
        ('library', 'std::operator+ wstring+wchar_t*',
         '10001DD0:60'),
        # std::operator+ wstring+wchar_t
        ('library', 'std::operator+ wstring+wchar_t',
         '10001E10:60'),
        # std::basic_ostream<wchar_t>::sentry constructor
        ('library', 'std::basic_ostream<wchar_t>::sentry constructor',
         '10001F20:86'),
        # std::basic_ostream sentry destructor
        ('library', 'std::basic_ostream sentry destructor',
         '10001F80:47 10002090:47'),
        # std::basic_istream sentry constructor
        ('library', 'std::basic_istream sentry constructor',
         '10001FB0:55 10001FF0:55'),
        # std::basic_ostream<char>::sentry constructor
        ('library', 'std::basic_ostream<char>::sentry constructor',
         '10002030:86'),
        # std::operator>>(istream,string)
        ('library', 'std::operator>>(istream,string)',
         '100020C0:314'),
        # MSVC stream catch funclet
        ('generated', 'MSVC stream catch funclet',
         '100021FA:38 1000238A:38 1000258C:38 10002760:38 100028FC:38 10002B0A:38'),
        # MSVC stream continuation fragment
        ('generated', 'MSVC stream continuation fragment',
         '10002223:109 100023B3:96 100025B5:104 10002789:109 10002925:96 10002B33:105'),
        # std::getline(istream,string,delimiter)
        ('library', 'std::getline(istream,string,delimiter)',
         '10002290:250'),
        # std::operator<<(ostream,string)
        ('library', 'std::operator<<(ostream,string)',
         '10002420:364'),
        # std::operator>>(wistream,wstring)
        ('library', 'std::operator>>(wistream,wstring)',
         '10002620:320'),
        # std::getline(wistream,wstring,delimiter)
        ('library', 'std::getline(wistream,wstring,delimiter)',
         '10002800:252'),
        # std::operator<<(wostream,wstring)
        ('library', 'std::operator<<(wostream,wstring)',
         '10002990:378'),
        # std::getline default-delimiter wrappers
        ('library', 'std::getline default-delimiter wrappers',
         '10002BD0:39 10002C00:39'),
        # std::vector destructor instantiations
        ('library', 'std::vector destructor instantiations',
         '10002C40:39 10002C80:39 10002CC0:39 10002CF0:39'),
        # SoundEvaluator scalar deleting destructor
        ('generated', 'SoundEvaluator scalar deleting destructor',
         '10002D60:73'),
        # OpenAL typed procedure-resolver template instantiation
        ('generated', 'OpenAL typed procedure-resolver template instantiation',
         '100036F0:38 10003720:38 10003750:38 10003780:38 100037B0:38 100037E0:38 '
         '10003810:38 10003840:38 10003870:38 100038A0:38 100038D0:38 10003900:38 '
         '10003930:38 10003960:38 10003990:38 100039C0:38 100039F0:38 10003A20:38 '
         '10003A50:38 10003A80:38 10003AB0:38 10003AE0:38 10003B10:38 10003B40:38 '
         '10003B70:38 10003BA0:38 10003BD0:38 10003C00:38 10003C30:38 10003C60:38 '
         '10003C90:38'),
        # OpenAL typed pointer-reset template instantiation
        ('generated', 'OpenAL typed pointer-reset template instantiation',
         '10003CC0:14 10003CD0:14 10003CE0:14 10003CF0:14 10003D00:14 10003D10:14 '
         '10003D20:14 10003D30:14 10003D40:14 10003D50:14 10003D60:14 10003D70:14 '
         '10003D80:14 10003D90:14 10003DA0:14 10003DB0:14 10003DC0:14 10003DD0:14 '
         '10003DE0:14 10003DF0:14 10003E00:14 10003E10:14 10003E20:14 10003E30:14 '
         '10003E40:14 10003E50:14 10003E60:14 10003E70:14 10003E80:14 10003E90:14 '
         '10003EA0:14'),
        # std exception hierarchy construction/destruction/what
        ('library', 'std exception hierarchy construction/destruction/what',
         '10003EC0:38 10003EF0:27 10003F10:14 10003F60:44 10003FC0:44 10007FD0:27 '
         '100082F0:44 100095A0:50'),
        # std::logic_error scalar deleting destructor
        ('generated', 'std::logic_error scalar deleting destructor',
         '10003F20:48'),
        # std::floor(float) wrapper
        ('library', 'std::floor(float) wrapper',
         '10004020:23'),
        # std::sqrt(float) wrapper
        ('library', 'std::sqrt(float) wrapper',
         '10004040:10'),
        # owning sample-list destructor
        ('generated', 'owning sample-list destructor',
         '10005890:16'),
        # std::list constructor
        ('library', 'std::list constructor',
         '10005CD0:22'),
        # std::list push_front
        ('library', 'std::list push_front',
         '10005CF0:55'),
        # owning sample-vector destructor
        ('generated', 'owning sample-vector destructor',
         '10006000:44'),
        # std::less<string>::operator()
        ('library', 'std::less<string>::operator()',
         '10007DF0:24'),
        # std iterator comparisons
        ('library', 'std iterator comparisons',
         '10007E70:21 10007EB0:21 10007EE0:21 100085C0:21 10008BC0:21 10008BE0:21 '
         '10008C00:18 100091B0:21 100091E0:21 10009200:21 10009690:21'),
        # std::pair<const string,int> constructors
        ('library', 'std::pair<const string,int> constructors',
         '10007F20:31 100085E0:31'),
        # std::vector::_Xlen
        ('library', 'std::vector::_Xlen',
         '10007F80:70 100080A0:70 10008120:70 100081A0:70'),
        # std::_Tree node _Isnil/_Color accessors
        ('library', 'std::_Tree node _Isnil/_Color accessors',
         '10007FF0:11 10008330:11'),
        # std::_Tree node left/parent/right/value address helpers
        ('library', 'std::_Tree node left/parent/right/value address helpers',
         '10008000:8 10008010:11 10008020:11 10008030:11'),
        # std vector iterator +=/-=
        ('library', 'std vector iterator +=/-=',
         '10008230:21 10008250:20 10008280:21 100082C0:21 10008C40:20'),
        # std vector iterator difference
        ('library', 'std vector iterator difference',
         '10008420:17 10008450:17 10009540:17 10009570:17'),
        # std list node constructor
        ('library', 'std list node constructor',
         '10008480:28'),
        # std::pair<iterator,bool> constructor
        ('library', 'std::pair<iterator,bool> constructor',
         '100084A0:24'),
        # std::_Tree max/min
        ('library', 'std::_Tree max/min',
         '100084C0:29 100084E0:28'),
        # std::_Tree iterator decrement/increment
        ('library', 'std::_Tree iterator decrement/increment',
         '10008510:81 10008570:75 10009670:12 10009680:12'),
        # std allocator allocate instantiations
        ('library', 'std allocator allocate instantiations',
         '10008680:24 100086A0:24 10008740:24 10008780:24 100087A0:30 10008810:23 '
         '100093B0:26 100093D0:26 100094C0:26 100094F0:26 10009520:32 100096C0:25'),
        # std allocator construct trivial word instantiations
        ('library', 'std allocator construct trivial word instantiations',
         '100086C0:19 10008830:19 100093F0:21 100096E0:21'),
        # std::fill pointer-range instantiations
        ('library', 'std::fill pointer-range instantiations',
         '100086F0:31 10008720:31 10008760:31'),
        # std::swap byte/word instantiations
        ('library', 'std::swap byte/word instantiations',
         '100087D0:21 10008A30:21 10008A50:21 10008C80:21 100099F0:21'),
        # MSVC vector destructor iterator
        ('generated', 'MSVC vector destructor iterator',
         '10008850:51'),
        # std::copy_backward trivial pointer instantiations
        ('library', 'std::copy_backward trivial pointer instantiations',
         '10008920:37 10008960:37 100089E0:37 10009770:37 100097B0:37 10009820:37'),
        # std::copy trivial pointer instantiations
        ('library', 'std::copy trivial pointer instantiations',
         '100089A0:42 10008AB0:42 10008AE0:42 10008B10:42 100097E0:42 100098C0:42 '
         '100098F0:42 10009920:42'),
        # std::fill_n pointer instantiations
        ('library', 'std::fill_n pointer instantiations',
         '10008A70:32 10008A90:32 10008B40:32 10009880:32 100098A0:32 10009950:32'),
        # std vector iterator postfix increment
        ('library', 'std vector iterator postfix increment',
         '10008B90:19'),
        # std::pair<pointer,pointer> constructor
        ('library', 'std::pair<pointer,pointer> constructor',
         '10008C20:24'),
        # std list/tree begin iterator result
        ('library', 'std list/tree begin iterator result',
         '100090F0:17 10009430:17'),
        # std list/tree end iterator result
        ('library', 'std list/tree end iterator result',
         '10009110:15 10009170:15 10009180:15'),
        # std::auto_ptr transfer constructor
        ('library', 'std::auto_ptr transfer constructor',
         '10009220:22'),
        # std::_Tree value address helper
        ('library', 'std::_Tree value address helper',
         '10009270:11'),
        # std vector iterator +/- offset
        ('library', 'std vector iterator +/- offset',
         '100092E0:20 10009300:26 10009360:20 10009390:20 100099D0:26'),
        # std::_Tree lower_bound<string,int>
        ('library', 'std::_Tree lower_bound<string,int>',
         '10009450:65'),
        # std::_Tree node constructor<string,int>
        ('library', 'std::_Tree node constructor<string,int>',
         '10009700:65'),
        # std::_Tree node scalar deleting destructor
        ('generated', 'std::_Tree node scalar deleting destructor',
         '10009850:34'),
        # std heap push/adjust<Sample*,SampleReadyLater>
        ('library', 'std heap push/adjust<Sample*,SampleReadyLater>',
         '10009980:71 10009A10:105'),
        # std sort median-of-three helper
        ('library', 'std sort median-of-three helper',
         '10009A80:92'),
        # std heap push with function comparator
        ('library', 'std heap push with function comparator',
         '10009AE0:81'),
        # std::rotate random-access helper
        ('library', 'std::rotate random-access helper',
         '10009B40:173'),
        ('library', 'std::list begin iterator',
         '1000A250:17'),
        ('library', 'std container begin/end iterator result',
         '1000A270:15 1000A2C0:15 1000A300:15 1000A570:15'),
        ('library', 'std list clear/destructor',
         '1000A280:42 1000A410:49'),
        ('library', 'std vector end iterator result',
         '1000A2D0:15 1000A310:15 1000A760:15'),
        ('library', 'std vector subscript',
         '1000A2E0:16 1000A320:16 1000AD80:16 10017CE0:16 10017CF0:16 10017D10:19'),
        ('library', 'std list iterator postincrement',
         '1000A350:18 10014D50:18'),
        ('library', 'std list sentinel allocation',
         '1000A380:111 10014990:111 10014A70:111'),
        ('generated', 'MSVC allocation cleanup funclet',
         '1000A3EF:9 1000A6A9:9 1000A82A:9 1000A8B5:9 1000B071:9 1000B481:9 1000BEF1:9 '
         '1001031F:9 100103AD:9 10010FB5:22 10012193:9 1001248C:9 100149FF:9 10014ADF:9 '
         '10014BB9:9 10014CB9:9'),
        ('library', 'std vector allocation helper',
         '1000A470:81 1000A510:81 1000A580:81 1000A5E0:87 10010AD0:85 10011FD0:88'),
        ('library', 'std tree lower_bound iterator wrapper',
         '1000A4D0:23 1000A4F0:23'),
        ('library', 'std list node allocation',
         '1000A640:105 10014B50:105 10014C50:105'),
        ('library', 'std list size increment',
         '1000A6C0:100 10014BD0:100 10014CD0:100'),
        ('library', 'std tree iterator increment/decrement wrappers',
         '1000A780:12 1000A790:12 1000A8E0:21'),
        ('library', 'std tree sentinel allocation',
         '1000A7A0:138'),
        ('library', 'std tree node allocation',
         '1000A840:117'),
        ('library', 'std fill_n pointer instantiations',
         '1000A900:32 1000A920:32 1000A9D0:32'),
        ('library', 'std copy trivial pointer instantiations',
         '1000A940:44 1000A970:44 1000A9A0:44'),
        ('library', 'std tree node value destruction',
         '1000A9F0:16 1000B5E0:19'),
        ('library', 'std heap pop helper',
         '1000AA40:43 1000ABE0:43'),
        ('library', 'std list distance',
         '1000AA70:27 1000B710:27'),
        ('library', 'std sort median-of-nine helper',
         '1000AA90:164'),
        ('library', 'std heap adjust with function comparator',
         '1000AB40:115'),
        ('library', 'std rotate wrappers',
         '1000ABC0:29 1000B9E0:37'),
        ('library', 'std list erase single',
         '1000AC40:49 10014E20:49'),
        ('library', 'std tree find string instantiations',
         '1000ACA0:85 1000AD00:85'),
        ('library', 'std list insert node',
         '1000ADA0:53'),
        ('library', 'std vector pop_back',
         '1000ADF0:38'),
        ('library', 'std vector destructor instantiations',
         '1000AE20:39 1000AE80:39 1000AEE0:39 1000BB00:39 1000BB30:39 1000BB60:39 1000BB90:39 '
         '1000BBC0:39 1000C4B0:39 1000C840:39 1000CAF0:39 10011190:54 100111D0:54 10012080:39'),
        ('library', 'std uninitialized_fill_n trivial pointer instantiations',
         '1000AE50:45 1000AEB0:45 1000B5B0:45'),
        ('library', 'std vector count insert',
         '1000AF10:554 1000B320:554 1000BD90:554'),
        ('library', 'std tree header construction',
         '1000B160:41 1000BC40:45 1000D1A0:43'),
        ('library', 'std tree insertion and rebalance',
         '1000B190:380'),
        ('library', 'std vector range erase',
         '1000B570:62'),
        ('library', 'std push_heap with SampleReadyLater',
         '1000B600:50'),
        ('library', 'std list construction',
         '1000B650:24 1000BA40:22 10014E70:22 10014ED0:22'),
        ('library', 'std list range erase',
         '1000B670:92'),
        ('library', 'std pop_heap with SampleReadyLater',
         '1000B6E0:45 1000C340:57'),
        ('library', 'std sort partition by median guess',
         '1000B730:453'),
        ('library', 'std list range insertion',
         '1000B900:104 1000C380:28'),
        ('generated', 'MSVC list insertion rollback funclet',
         '1000B968:46'),
        ('library', 'std make_heap with function comparator',
         '1000B9A0:64 1000C3A0:41'),
        ('library', 'std pop_heap with function comparator',
         '1000BA10:45 1000C470:57'),
        ('library', 'std list push_front',
         '1000BA60:55 10014EF0:55'),
        ('library', 'std list pop_front/pop_back',
         '1000BAA0:35 1000BAD0:36'),
        ('library', 'std vector single insert wrapper',
         '1000BBF0:72 1000BC70:72 10011110:113 100118A0:72 10012290:72'),
        ('library', 'std tree insert unique',
         '1000BCC0:205'),
        ('library', 'std tree erase and rebalance',
         '1000BFF0:624'),
        ('library', 'std exception hierarchy destruction/copy',
         '1000C290:27 1000C2B0:50'),
        ('library', 'std tree erase subtree',
         '1000C2F0:54'),
        ('library', 'std insertion sort with function comparator',
         '1000C3D0:160'),
        ('library', 'std priority_queue pop/push',
         '1000C500:98 1000CA10:69'),
        ('library', 'std vector push_back',
         '1000C570:80 1000C5C0:80'),
        ('library', 'std tree hinted insert unique',
         '1000C610:415'),
        ('library', 'std vector resize',
         '1000C7B0:135 1000CAD0:18'),
        ('library', 'std tree clear',
         '1000C870:43'),
        ('library', 'std list splice overloads',
         '1000C8A0:72 1000CBE0:90 1000CC40:43 1000CC70:118'),
        ('library', 'std list merge with SamplePriorityOrder',
         '1000C8F0:206'),
        ('library', 'std sort_heap with function comparator',
         '1000C9C0:75'),
        ('library', 'std map string to int subscript',
         '1000CA60:101'),
        ('library', 'std tree range erase',
         '1000CB20:176'),
        ('library', 'std sort introsort and wrapper',
         '1000CCF0:228 1000CE60:33'),
        ('library', 'std tree destructor instantiations',
         '1000CE20:34 1000CEC0:34 1000D120:34 1000D160:34 1000D200:34'),
        ('library', 'std list swap',
         '1000CE90:36'),
        ('library', 'std list sort with SamplePriorityOrder',
         '1000CF00:472'),
        ('library', 'std asin float wrapper',
         '1000D650:13'),
        ('library', 'std atan2 float wrapper',
         '1000D660:13 1000D6E0:13'),
        ('library', 'std sqrt float wrapper',
         '1000D670:10'),
        ('generated', 'Mat3 implicit copy assignment',
         '1000F5D0:64'),
        ('library', 'std allocator deallocate instantiations',
         '10010030:12 10010710:12 100143E0:12 10014470:12'),
        ('library', 'std list string node constructor',
         '100100C0:37'),
        ('library', 'std list node allocator',
         '10010110:24 10010200:26 100145D0:24 10014630:24 100147A0:26 100147F0:26'),
        ('library', 'std list string begin iterator',
         '10010180:17'),
        ('library', 'std list string end iterator',
         '100101A0:15 100101E0:15'),
        ('generated', 'std list string node scalar deleting destructor',
         '10010270:34'),
        ('library', 'std list string sentinel allocation',
         '100102B0:111'),
        ('library', 'std list string node allocation',
         '10010340:109'),
        ('library', 'std list string size increment',
         '100103D0:100'),
        ('library', 'std list string value destruction',
         '10010450:16 100104B0:19'),
        ('library', 'std list string construction',
         '100104D0:22'),
        ('library', 'std list string push_back',
         '100104F0:53'),
        ('library', 'std list string clear',
         '10010530:52'),
        ('library', 'std list string destructor instantiations',
         '10010570:17 10010590:17'),
        ('generated', 'ISoundProvider scalar deleting destructor',
         '100105C0:31'),
        ('generated', 'ProviderInfo implicit constructor/destructor',
         '10010600:22 10010620:21'),
        ('library', 'std vector ProviderInfo size',
         '10010640:33'),
        ('library', 'std vector length error',
         '100106B0:70 10012030:70 10017E10:70 10017E90:70'),
        ('library', 'std vector ProviderInfo iterator addition',
         '10010750:25 10010970:27'),
        ('generated', 'ProviderInfo implicit copy constructor/assignment',
         '10010770:64 10010810:64'),
        ('library', 'std vector ProviderInfo iterator distance',
         '100107C0:33 100109C0:35'),
        ('library', 'std allocator ProviderInfo allocate',
         '100107F0:28 100109A0:30'),
        ('library', 'std copy_backward ProviderInfo',
         '10010860:91 10010A40:32'),
        ('library', 'std allocator ProviderInfo construct',
         '100108C0:67 10010A60:69'),
        ('generated', 'ProviderInfo scalar deleting destructor',
         '10010910:42'),
        ('library', 'std vector ProviderInfo begin/end',
         '10010940:15 10010950:15'),
        ('library', 'std fill ProviderInfo',
         '100109F0:78'),
        ('library', 'std allocator ProviderInfo destroy',
         '10010AB0:26 10010B30:29'),
        ('library', 'std uninitialized_copy instantiations',
         '10010B50:106 10010CB0:36 10010D40:32 100121B0:105'),
        ('generated', 'MSVC uninitialized range cleanup funclet',
         '10010BBA:37 10010C5A:37 10011076:43 10012219:9'),
        ('library', 'std uninitialized_fill_n ProviderInfo',
         '10010BF0:106 10010CE0:36 10010D60:46'),
        ('library', 'std destroy ProviderInfo range',
         '10010C80:44 10010D10:44 10010D90:46'),
        ('library', 'std vector count insert ProviderInfo',
         '10010DC0:764'),
        ('library', 'std vector push_back instantiations',
         '10011210:137 10011840:82 10012230:82'),
        ('library', 'std vector reserve unsigned int',
         '100120B0:224'),
        ('library', 'std vector count insert unsigned int',
         '100122E0:712'),
        ('library', 'std copy trivial unsigned int',
         '100125C0:42'),
        ('library', 'std log float wrapper',
         '100126B0:14'),
        ('library', 'std list node constructor',
         '10014520:28 10014540:28'),
        ('library', 'std list begin iterator',
         '10014890:17 10014910:17'),
        ('library', 'std list end iterator',
         '100148B0:15 10014930:15'),
        ('library', 'std list clear instantiations',
         '100148C0:42 10014950:42'),
        ('library', 'std list destructor instantiations',
         '10014A20:49 10014B00:49'),
        ('library', 'std list insert node instantiations',
         '10014D90:53 10014DE0:53'),
        ('library', 'std list push_back instantiations',
         '10014E90:53 10014F60:53'),
        ('library', 'std list pop_front',
         '10014F30:35'),
        ('generated', 'StaticSample scalar deleting destructor',
         '10014FA0:87'),
        ('library', 'std log10 float wrapper',
         '10015030:14'),
        ('generated', 'Reverb implicit trivial destructor',
         '100150A0:1'),
        ('generated', 'Sample scalar deleting destructor',
         '10015730:61'),
        ('generated', 'Sound chooseSlot shared continuation fragment',
         '10016792:708'),
        ('library', 'std vector EnvelopePoint size',
         '10017800:30'),
        ('library', 'std vector iterator addition',
         '10017880:21 100178A0:21 100178C0:21 10017BF0:20 10017C10:20 10017C40:23 10017EF0:21'),
        ('library', 'std vector iterator distance',
         '100178F0:17 10017C60:17'),
        ('generated', 'Math::Vec3 implicit copy assignment',
         '10017920:28'),
        ('generated', 'Mat4 implicit copy assignment',
         '100179C0:106'),
        ('generated', 'null sound node static construction helper',
         '10017AD0:170'),
        ('library', 'std vector begin iterator',
         '10017BD0:15 10017BE0:15 10017D00:15'),
        ('generated', 'Sound deleting destructor variant',
         '10017C90:40'),
        ('library', 'std vector destructor instantiation',
         '10017D30:39'),
        ('library', 'std swap word instantiation',
         '10017FD0:19'),
        ('library', 'std fill EnvelopePoint',
         '10017FF0:51'),
    )
    libraries, generated = {}, {}
    for kind, name, entries in groups:
        for entry in entries.split():
            address, size = entry.split(":")
            a = int(address, 16)
            if a not in functions or functions[a]["size"] != int(size):
                continue
            evidence = "reviewed-x86-helper:" + name
            if kind == "library":
                libraries[("BF2Audio.dll", a)] = ("stl" if name.startswith("std") else "crt", evidence)
            else:
                generated[("BF2Audio.dll", a)] = evidence
    return libraries, generated

def audio_libraries(pe, functions, ranges):
    """Inspected codec, STL and CRT bodies in the exact 1.50 audio image.

    The Ogg mask and CRC tables agree with upstream bitwise.c/framing.c. The
    framing block begins with the page-header accessor family and ends with
    packet_clear; the bitwise block begins at writeinit and ends at writecopy.
    The enclosing codec block is anchored by the four Vorbis header routines at
    0x10025620/0x10025770/0x10025870/0x100259A0, their marker references at
    0x1003FE34/3C/64/6C, and floor/residue/mapping callback tables. Its only
    outgoing direct calls are the CRT helpers at 0x10037989/100379B0/10037A58/
    10037AF0/10037B24/10037B30/10037B50/10037C00. No engine call establishes
    additional codec ownership outside these inspected contiguous blocks.
    This is library attribution, not an assertion of the vendored version.
    """
    expected = "f8f9ae26dc93c929745541ea587e978bb1122d0a093c212edbe81a3116303d28"
    if hashlib.sha256(pe.data).hexdigest() != expected:
        return {}
    masks = b"".join(struct.pack("<I", (1 << i) - 1) for i in range(33))
    crc = []
    for i in range(256):
        value = i << 24
        for _ in range(8):
            value = ((value << 1) ^ (0x04c11db7 if value & 0x80000000 else 0)) & 0xffffffff
        crc.append(value)
    for address, pattern in ((0x1003F4D0, masks), (0x1003FA18, struct.pack("<256I", *crc))):
        off = pe.off(address)
        if pe.data[off:off + len(pattern)] != pattern:
            raise ValueError("audio library table mismatch")
    out = {}
    for addr in functions:
        if not 0x1001D1B0 <= addr < 0x10037630:
            continue
        if any(a < 0x1001D1B0 or a + n > 0x10037630 for a, n in ranges[("BF2Audio.dll", addr)]):
            raise ValueError("audio library body outside identified block")
        ogg = 0x1001E4E0 <= addr < 0x1001EA50 or 0x10023B50 <= addr < 0x10024B00
        lib = "libogg" if ogg else "libvorbis"
        detail = ("identified-static-library-block:0x1001E4E0..0x1001EA50|0x10023B50..0x10024B00; "
                  "mask table 0x1003F4D0 (33 words); CRC table 0x1003FA18 (256 words)" if ogg else
                  "identified-static-library-block:0x1001D1B0..0x10037630 excluding libogg blocks; "
                  "header markers 0x1003FE34|0x1003FE3C|0x1003FE64|0x1003FE6C; "
                  "backend tables 0x1003F5E0|0x1003F9F8|0x10040320|0x100462BC|0x100462D4")
        out[("BF2Audio.dll", addr)] = lib, detail
    # Inspected MSVC STL instantiations, not neighbouring application methods.
    # The lower two runs implement EnvelopePoint/float vector and sort kernels;
    # the upper run implements Sound* vector and GreaterMinDistance sort kernels.
    # Their copy/fill/iterator, 1.5x growth, GCD rotation, median-of-nine,
    # insertion-sort and heap fallback bodies were read in full. Application
    # comparators can be inlined in these template bodies; that does not make
    # the containing sort kernel another source member. Catch funclets have
    # separate compiler attribution below.
    catches = {0x100185B6, 0x10018A66, 0x100197C3, 0x10019C78, 0x1001C061}
    blocks = (
        (0x10018030, 0x10019130, "9b06174c98b75452e16033c0ac9414f3ebc6a17314c65238355852ba9ba95a16",
         "EnvelopePoint/float copy, vector and sort kernels"),
        (0x10019660, 0x1001A0B0, "a5d8ff8a6e6ce3920858d1ab54538c702f8ee7bb1f68d1ebaac96067471493bc",
         "EnvelopePoint/float vector growth, resize and sort kernels"),
        (0x1001B490, 0x1001C870, "a4545ea955b5698cb0d2a22b8f288512e5c5fcfcff24c6c0a1a01bcde5d1ba37",
         "Sound* vector and minimum-distance sort kernels"))
    for lo, hi, digest, detail in blocks:
        # Bind the exact inspected entries, sizes and disjoint body ranges too:
        # a new inventory entry inside a run must be reviewed independently.
        entries = [(a, functions[a]["size"], ranges[("BF2Audio.dll", a)])
                   for a in sorted(functions) if lo <= a < hi and a not in catches]
        if not entries:
            continue
        if hashlib.sha256(json.dumps(entries).encode()).hexdigest() != digest:
            raise ValueError("audio STL function inventory changed")
        for addr, _, body_ranges in entries:
            if any(a < lo or a + n > hi for a, n in body_ranges):
                raise ValueError("audio STL body outside inspected block")
            out[("BF2Audio.dll", addr)] = "stl", "identified-template-body:" + detail
    for addr, body_ranges, detail in (
            (0x10037A58, [(0x10037A58, 117)], "_ftol2; x87 integer conversion and signed fractional correction"),
            (0x10037E8E, [(0x10037E8E, 24)], "vector-destructor unwind arm; __ArrayUnwind call 0x10037EA0"),
            (0x10037FBA, [(0x10037FBA, 45), (0x10037FEE, 16)],
             "RTC termination; empty callback range 0x1003C06C; registered at 0x10037C88")):
        if addr in functions:
            if ranges[("BF2Audio.dll", addr)] != body_ranges:
                raise ValueError("audio CRT body ranges changed")
            out[("BF2Audio.dll", addr)] = "crt", "checked-runtime-body:" + detail
    return out


def audio_compiler(pe, functions, ranges):
    """Exact retail-audio EH entry stubs, catch funclets and deleting wrapper."""
    if hashlib.sha256(pe.data).hexdigest() != "f8f9ae26dc93c929745541ea587e978bb1122d0a093c212edbe81a3116303d28":
        return {}
    out, handlers = {}, {}
    for addr in range(0x10038030, 0x10038220, 16):
        if addr not in functions:
            continue
        off = pe.off(addr)
        body = pe.data[off:off + 10]
        if (ranges[("BF2Audio.dll", addr)] != [(addr, 10)] or body[0] != 0xb8 or body[5] != 0xe9
                or addr + 10 + struct.unpack_from("<i", body, 6)[0] != 0x10037910
                or pe.data[pe.off(0x10037910):pe.off(0x10037910) + 6] != b"\xff\x25\x7c\x91\x03\x10"
                or pe.imports.get(0x1003917C) != "MSVCR71.dll!__CxxFrameHandler"
                or addr not in pe.safe_seh):
            raise ValueError("audio EH handler shape changed")
        info = struct.unpack_from("<I", body, 1)[0]
        if pe.section(info) != ".rdata" or pe.dword(info) != 0x19930520:
            raise ValueError("audio EH FuncInfo changed")
        out[("BF2Audio.dll", addr)] = "eh-frame-handler:SafeSEH; FuncInfo 0x%08X; tail __CxxFrameHandler" % info
        count, table = pe.dword(info + 12), pe.dword(info + 16)
        for i in range(count):
            row = table + 20 * i
            for j in range(pe.dword(row + 12)):
                slot = pe.dword(row + 16) + 16 * j + 12
                handlers[pe.dword(slot)] = slot
    for addr in (0x100185B6, 0x10018A66, 0x100197C3, 0x10019C78, 0x1001C061):
        if addr in functions:
            if addr not in handlers or ranges[("BF2Audio.dll", addr)] != [(addr, 9)]:
                raise ValueError("audio catch funclet changed")
            out[("BF2Audio.dll", addr)] = "eh-catch-funclet:FuncInfo catch-handler slot 0x%08X; template cleanup/rethrow" % handlers[addr]
    if 0x1001AFB0 in functions:
        if ranges[("BF2Audio.dll", 0x1001AFB0)] != [(0x1001AFB0, 38), (0x1001AFD9, 7)]:
            raise ValueError("audio SoundFile deleting wrapper changed")
        out[("BF2Audio.dll", 0x1001AFB0)] = (
            "scalar-deleting-destructor:SoundFile; table 0x1003B694; unload 0x1001AAA0; "
            "string destruction; flag &1; delete 0x10037690; returns this; ret 4")
    return out


def export_qual(name):
    """Decode only the scope/name of ordinary MSVC exports; operators stay unmatched."""
    m = re.match(r"\?\?([01])([^@]+)@(.+?)@@", name)
    if m:
        cls, scope = m.group(2), m.group(3).split("@")
        return "::".join(list(reversed(scope)) + [cls, ("~" if m.group(1) == "1" else "") + cls])
    m = re.match(r"\?([^?@]+)@(.+?)@@", name)
    if m:
        return "::".join(list(reversed(m.group(2).split("@"))) + [m.group(1)])
    if re.fullmatch(r"[A-Za-z_]\w*", name):
        return name
    return None


def qualified(d):
    return "::".join(d.get("namespaces", []) + d["comps"])


def signature(d):
    """Qualified parser identity with parameter types and member constness."""
    return qualified(d) + "(" + ", ".join(d["types"]) + ")" + (" const" if d["const"] else "")


def tie_claims(ties, funcs, defs):
    """Validate a hand-evidenced table; never choose among ambiguous definitions."""
    claims, conflicts, seen = {}, [], set()
    for row in ties:
        if set(row) != set(TIE_COLS) or not all(row.get(c, "") for c in TIE_COLS):
            raise ValueError("ties.csv: missing/extra columns or empty field")
        if (row["evidence"] not in TIE_EVIDENCE or
                not re.fullmatch(r"0x[0-9a-fA-F]{8}", row["address"]) or
                not row["file"].startswith("Code/") or ".." in Path(row["file"]).parts):
            raise ValueError("ties.csv: invalid evidence, address or source path")
        key = row["image"], int(row["address"], 16)
        if key in seen or key[1] not in funcs.get(key[0], {}):
            raise ValueError("ties.csv: duplicate or unknown function " + str(key))
        seen.add(key)
        candidates = [d for d in defs if d["file"] == row["file"] and
                      (signature(d) == row["symbol"] or qualified(d) == row["symbol"])]
        if not candidates:
            raise ValueError("ties.csv: no source definition for " + row["symbol"])
        if len(candidates) != 1:
            conflicts.append((*key, ["%s:%d" % (d["file"], d["line"]) for d in candidates]))
            claims[key] = []
        else:
            claims[key] = [("def", candidates[0], "tie-" + row["evidence"] + ":" + row["detail"])]
    return claims, conflicts


def collect_source(key):
    expected = set(mc.files_under(PATHS[key]))
    # Explicit image tags outside the expected paths are usable; bare shared addresses are not.
    rels = set(expected)
    names = [image for image, _ in IMAGES[key]]
    for root, dirs, files in os.walk(os.path.join(REPO, "Code")):
        dirs[:] = sorted(d for d in dirs if d not in ("External", "Archive", "Tests"))
        for name in sorted(files):
            if name.endswith(mc.EXTS):
                rel = os.path.relpath(os.path.join(root, name), REPO)
                if any(re.search(re.escape(img), mc.read(rel), re.I) for img in names):
                    rels.add(rel)
    return sorted(rels), expected


def match_rows(funcs, result, images, previous, head, library_evidence=None, ties=(), compiler_evidence=None):
    claims = collections.defaultdict(list)
    cites = {}
    defs = result["defs"]
    for kind, items in (("def", defs), ("decl", result["decls"]),
                        ("citation", result["citations"])):
        for d in items:
            cand = addresses(d["comment"], d["file"], funcs)
            if not cand:
                continue
            target = d
            if kind == "decl":
                matches = [x for x in defs if x["comps"] == d["comps"]
                           and x["nparams"] == d["nparams"] and x["const"] == d["const"]
                           and (default_image(x["file"]) == cand[0][0]
                                or cand[0] in addresses(x["comment"], x["file"], funcs))]
                if len(matches) == 1:
                    target = matches[0]
            target_kind = "def" if kind == "decl" and target is not d else kind
            if kind == "citation":
                target = dict(d, comps=[d["label"] or d["name"]], body=d["text"])
            claims[cand[0]].append((target_kind, target, "address-comment"))
            for c in cand[1:]:
                cites.setdefault(c, "%s:%d" % (d["file"], d["line"]))
    for rel, line, text, fn in result["invocations"]:
        cand = addresses(text, rel, funcs)
        if cand:
            claims[cand[0]].append(("macro", {"file": rel, "line": line, "comps": [fn]}, "address-macro"))
    # A PE export establishes the image as well as the function name. No fuzzy matching.
    for image, pe in images.items():
        for addr, names in sorted(pe.exports.items()):
            if addr not in funcs[image] or claims[(image, addr)]:
                continue
            matches = []
            for name in names:
                qual = export_qual(name)
                if qual is None:
                    continue
                candidates = [d for d in defs if (qualified(d) == qual or
                              "::" not in qual and d["comps"] == [qual]
                              and re.search(r'extern\s+"C"', d.get("head", "")))
                              and default_image(d["file"]) == image]
                if len(candidates) == 1:
                    matches.append(("def", candidates[0], "export-name:" + name))
            claims[(image, addr)].extend(matches)
    table_claims, conflicts = tie_claims(ties, funcs, defs)
    # Existing citations/exports have precedence, but a table may not claim their
    # definition for a second address. Multiple candidates remain visible and open.
    owners = collections.defaultdict(set)
    for key, own in claims.items():
        for kind, d, _ in own:
            if kind == "def":
                owners[(key[0], id(d))].add(key)
    for key, own in table_claims.items():
        if not claims[key]:
            for _, d, _ in own:
                owners[(key[0], id(d))].add(key)
    for key, own in table_claims.items():
        if claims[key]:
            continue
        if own and len(owners[(key[0], id(own[0][1]))]) > 1:
            conflicts.append((*key, ["definition also claimed at " + ", ".join(
                "0x%08X" % a for _, a in sorted(owners[(key[0], id(own[0][1]))]))]))
        else:
            claims[key].extend(own)
    rows, tied = [], set()
    for image, functions in funcs.items():
        for addr, f in sorted(functions.items()):
            own = claims[(image, addr)]
            bodies = {id(d) for kind, d, _ in own if kind != "decl"}
            unique = []
            for item in own:
                if not any(item[1] is x[1] for x in unique):
                    unique.append(item)
            if bodies:
                unique = [x for x in unique if x[0] != "decl"]
            if len(unique) > 1:
                conflicts.append((image, addr, ["%s:%d" % (d["file"], d["line"]) for _, d, _ in unique]))
                unique = []
            kind, d, evidence = unique[0] if unique else (None, None, "")
            library, lib_evidence = library_name(f)
            if library_evidence and (image, addr) in library_evidence:
                library, lib_evidence = library_evidence[(image, addr)]
            generated = (compiler_evidence or {}).get((image, addr), "")
            st = status(f, kind, d, result["stopping"], library, generated)
            if d and kind != "decl" and st != "generated":
                tied.add(id(d))
            if st == "generated":
                # A deleting-wrapper citation cannot consume the source dtor.
                d = None
            address = "0x%08X" % addr
            prior = previous.get((image, address), {})
            commit = (prior.get("commit") if prior.get("status") == st else "") or head
            rows.append(dict(image=image, address=address, size=f["size"],
                             symbol=signature(d) if d and evidence.startswith("tie-") else
                             "::".join(d["comps"]) if d else (f["ns"] + "::" if f["ns"] else "") + f["name"],
                             file=d["file"] if d else "", status=st,
                             commit=commit if st in ("done", "chosen") else "",
                             file_inferred="0" if d else "", library=library,
                             cited=cites.get((image, addr), ""),
                             evidence=lib_evidence if st == "library" else
                             generated if st == "generated" else
                             "ghidra-thunk" if st == "skip" else evidence))
    return rows, conflicts, tied


def read_csv(path, delimiter=","):
    with open(path, newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream, delimiter=delimiter))


def read_ties(path):
    if not Path(path).exists():
        return []
    with open(path, newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != list(TIE_COLS):
            raise ValueError("ties.csv: expected columns " + ",".join(TIE_COLS))
        return list(reader)


def comparison_sample(ties, rows):
    """Reproduce the 30+30 private comparisons; selection never asserts agreement.

    Pass the concatenated tables for all five tracks. Sparse categories return
    fewer rows rather than borrowing a twin's identity or inventing a result.
    """
    rng = random.Random(SAMPLE_SEED)
    selected_ties, selected_classes = [], []
    for image, count in (("BF2Audio.dll", 8), ("BF2VoipServer.dll", 8),
                         ("TextureAtlasBuilder.dll", 8), ("Memory.dll", 6)):
        options = sorted((r for r in ties if r["image"] == image), key=lambda r: r["address"])
        selected_ties += rng.sample(options, min(count, len(options)))
    plan = {
        "BF2Audio.dll": ("libvorbis", "libogg", "crt-initializer", "crt-exit-callback", "scalar-deleting-destructor"),
        "BF2VoipServer.dll": ("crt", "stl", "crt-initializer", "crt-exit-callback", "eh-unwind-only"),
        "BF2VoipServer.exe": ("crt", "stl", "crt-initializer", "eh-unwind-only", "scalar-deleting-destructor"),
        "TextureAtlasBuilder.dll": ("dxerr9", "crt", "security-cookie-runtime", "scalar-deleting-destructor", "vector-deleting-destructor"),
        "Memory.dll": ("stl", "crt", "crt-initializer", "crt-exit-callback", "scalar-deleting-destructor"),
        "BF2ServerLauncher.exe": ("mfc", "minizip", "zlib", "eh-unwind-only", "crt-initializer"),
    }
    for image, kinds in plan.items():
        for kind in kinds:
            options = sorted((r for r in rows if r["image"] == image and (
                r["status"] == "library" and (r["library"] == kind or r["evidence"].split(":")[0] == kind)
                or r["status"] == "generated" and r["evidence"].split(":")[0] == kind)), key=lambda r: r["address"])
            if options:
                selected_classes.append(rng.choice(options))
    return selected_ties, selected_classes


def write_csv(path, columns, rows, delimiter=","):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=columns, lineterminator="\n", delimiter=delimiter)
        writer.writeheader()
        writer.writerows(rows)


def supplement(key, export, augmented, output):
    """Record added functions and their exact ranges without changing supplied rows."""
    extras, extra_ranges = [], []
    for image, sub in IMAGES[key]:
        original = rl.load_functions(Path(export) / sub / "functions.tsv")
        newer = rl.load_functions(Path(augmented) / sub / "functions.tsv")
        for addr, f in original.items():
            if addr not in newer or newer[addr]["size"] != f["size"]:
                raise ValueError("supplement changed original function %s 0x%08X" % (image, addr))
        seeds = {int(r["address"], 16): r["evidence"]
                 for r in read_csv(Path(augmented) / sub / "roots.tsv", "\t")}
        added = set(newer) - set(original)
        for addr in sorted(added):
            if addr not in seeds:
                raise ValueError("new function has no entry evidence: 0x%08X" % addr)
            f = newer[addr]
            extras.append(dict(image=image, address="0x%08X" % addr, size=f["size"],
                               symbol=(f["ns"] + "::" if f["ns"] else "") + f["name"],
                               thunk="1" if f["thunk"] else "0", evidence=seeds[addr]))
        for r in read_csv(Path(augmented) / sub / "ranges.tsv", "\t"):
            if int(r["entry"], 16) in added:
                extra_ranges.append(dict(image=image, **r))
    write_csv(output / "extra-functions.csv", ("image", "address", "size", "symbol", "thunk", "evidence"), extras)
    write_csv(output / "extra-ranges.csv", ("image", "entry", "address", "size"), extra_ranges)


def load_inputs(key, export, output):
    funcs, counts, ranges = {}, {}, collections.defaultdict(list)
    extras = read_csv(output / "extra-functions.csv") if (output / "extra-functions.csv").exists() else []
    for image, sub in IMAGES[key]:
        path = Path(export) / sub / "functions.tsv"
        raw = read_csv(path, "\t")
        funcs[image] = rl.load_functions(path)
        original_entries = set(funcs[image])
        if len(raw) != len(funcs[image]):
            raise ValueError("duplicate function entries: " + str(path))
        counts[image] = len(raw)
        for r in extras:
            if r["image"] != image:
                continue
            addr, size = int(r["address"], 16), int(r["size"])
            if addr in funcs[image] or size <= 0 or not r["evidence"]:
                raise ValueError("invalid or duplicate supplement at " + r["address"])
            funcs[image][addr] = dict(addr=addr, size=size, thunk=r.get("thunk") == "1",
                                      name=r.get("symbol") or "FUN_%08x" % addr, ns="")
        range_path = Path(export) / sub / "ranges.tsv"
        if not range_path.exists():
            raise ValueError("missing exact body ranges: " + str(range_path))
        for r in read_csv(range_path, "\t"):
            addr, start, size = int(r["entry"], 16), int(r["address"], 16), int(r["size"])
            if addr in original_entries:
                ranges[(image, addr)].append((start, size))
        for r in read_csv(output / "extra-ranges.csv") if (output / "extra-ranges.csv").exists() else []:
            if r["image"] == image:
                ranges[(image, int(r["entry"], 16))].append((int(r["address"], 16), int(r["size"])))
        for addr, f in funcs[image].items():
            rs = sorted(ranges[(image, addr)])
            if (sum(n for _, n in rs) != f["size"] or not any(a <= addr < a + n for a, n in rs)
                    or any(n <= 0 for _, n in rs)
                    or any(a + n > b for (a, n), (b, _) in zip(rs, rs[1:]))):
                raise ValueError("body ranges differ from function list: %s 0x%08X" % (image, addr))
    return funcs, counts, ranges


def coverage(pe, ranges):
    va, size, raw, raw_size = pe.extents[".text"]
    if size > raw_size:
        raise ValueError(".text has unbacked virtual bytes")
    data, mask = pe.data[raw:raw + size], bytearray(size)
    for start, n in ranges:
        lo, hi = max(va, start), min(va + size, start + n)
        if lo < hi:
            mask[lo - va:hi - va] = b"\1" * (hi - lo)
    gaps, i = [], 0
    while i < size:
        if mask[i]:
            i += 1
            continue
        lo = i
        while i < size and not mask[i]:
            i += 1
        padding = lo > 0 and i < size and all(b in (0x90, 0xcc) for b in data[lo:i])
        gaps.append((va + lo, i - lo, "padding" if padding else "unexplained"))
    return dict(start=va, size=size, covered=sum(mask), gaps=gaps,
                padding=sum(n for _, n, kind in gaps if kind == "padding"),
                unexplained=sum(n for _, n, kind in gaps if kind == "unexplained"))


def gap_evidence(pe, ranges):
    """Describe relocated pointers and DxErr9 switch arms without counting them as functions."""
    covered = {a for start, size in ranges for a in range(start, start + size)}
    pointer_slots = [a for a in pe.relocations if pe.section(a) == ".text"
                     and not any(a + i in covered for i in range(4))
                     and pe.section(pe.dword(a)) == ".text"]
    arms = set()
    for slot in pointer_slots:
        a = pe.dword(slot)
        if a in covered:
            continue
        off = pe.off(a)
        # Leaf switch arms return a string through a common epilogue. They are basic
        # blocks, not callable entry points; the table has a relocation for each label.
        if pe.data[off:off + 1] != b"\xb8" or pe.data[off + 5:off + 6] != b"\xe9":
            continue
        string = pe.dword(a + 1)
        target = a + 10 + struct.unpack_from("<i", pe.data, off + 6)[0]
        if (not any(a + i in covered for i in range(10))
                and pe.section(string) in (".rdata", ".data") and target in covered
                and a + 1 in pe.relocations):
            arms.add(a)
    return len(pointer_slots), len(arms)


def open_context(image, start, end):
    """Inspected region context only; never consumed by attribution/status rules."""
    regions = {
        "BF2Audio.dll": ((0x10001000, 0x1001D1B0, "engine/provider/container code"),
                         (0x10037630, 0x10038400, "heap adapters, CRT and EH machinery")),
        "BF2VoipServer.dll": ((0x10001000, 0x10005400, "voice facade/instance and container helpers"),
                             (0x10005400, 0x1000A000, "voice debug/routing and container helpers"),
                             (0x1000A000, 0x1001F400, "shared engine/network/console and container code"),
                             (0x1001F400, 0x10021000, "CRT/EH machinery")),
        "BF2VoipServer.exe": ((0x00401000, 0x00403000, "standalone shell/console and container helpers"),
                             (0x00403000, 0x00420E00, "shared engine/console and container code"),
                             (0x00420E00, 0x00423000, "CRT/EH machinery")),
        "TextureAtlasBuilder.dll": ((0x10001000, 0x10001E60, "container helpers"),
                                    (0x10001E60, 0x10002170, "rectangle packer"),
                                    (0x10002170, 0x10008C70, "atlas/configuration and container code"),
                                    (0x10008C70, 0x10009202, "heap adapters and CRT machinery"),
                                    (0x1001A000, 0x1001B000, "runtime/EH machinery")),
        "Memory.dll": ((0x10001000, 0x100032D0, "allocation/threading and container code"),
                       (0x10003DDE, 0x10004400, "CRT/EH machinery")),
        "BF2ServerLauncher.exe": ((0x00401000, 0x00432800, "application/settings/UI and container code"),
                                  (0x00432800, 0x0048C900, "shared engine/file/console and container code"),
                                  (0x0048C900, 0x0049DE60, "custom UI and framework headers/macros"),
                                  (0x0049DE60, 0x004A1530, "compression/archive library region"),
                                  (0x004A1530, 0x004AB000, "CRT/EH machinery")),
    }
    labels = [label for lo, hi, label in regions.get(image, ()) if lo < end and start < hi]
    return "unidentified; appears among " + "; ".join(labels) if labels else "unidentified"


def summary(key, rows, counts, ranges, images, result, expected, tied, conflicts, head, extra_rows=(), ambiguous=(), ties=()):
    lines = ["# %s ledger summary" % key, "",
             "`done` means a source body was tied to a function; it is not a fidelity review.",
             "`chosen` also counts as covered source, and records a deliberate replacement.", "",
             "Generated by `tools/tracks/pe_ledger.py` at %s. Do not edit by hand." % head, "",
             "All supplied functions are retained, including thunks (`skip`); supplements add rows.",
             "Bytes in the status table are function-body sizes, not address spans or unique coverage.", "",
             "| image | status | rows | bytes |", "|---|---|---:|---:|"]
    for image, _ in IMAGES[key]:
        for st in STATUSES:
            selected = [r for r in rows if r["image"] == image and r["status"] == st]
            lines.append("| %s | %s | %d | %d |" % (image, st, len(selected), sum(r["size"] for r in selected)))
    lines += ["", "## Input completeness", "",
              "Exact Ghidra body ranges are required: a size is a byte count and may describe disjoint ranges.",
              "Coverage is the union of those ranges inside the PE section's virtual extent, excluding raw-file alignment.",
              "Only whole uncovered int3/nop gaps between bodies are padding; all other uncovered bytes are unexplained.", "",
              "| image | supplied rows | extra rows | .text bytes | covered | padding | unexplained |",
              "|---|---:|---:|---:|---:|---:|---:|"]
    for image, pe in images.items():
        image_ranges = [r for (img, _), rs in ranges.items() if img == image for r in rs]
        cov = coverage(pe, image_ranges)
        lines.append("| %s | %d | %d | %d | %d | %d | %d |" % (
            image, counts[image], sum(r["image"] == image for r in rows) - counts[image],
            cov["size"], cov["covered"], cov["padding"], cov["unexplained"]))
        lines += ["", "%s: largest unexplained gaps (start, bytes): %s." % (image, ", ".join(
            "0x%08X, %d" % (a, n) for a, n, _ in sorted(
                (g for g in cov["gaps"] if g[2] == "unexplained"), key=lambda g: (-g[1], g[0]))[:10]))]
        pointers, arms = gap_evidence(pe, image_ranges)
        lines += ["", "%s: %d uncovered relocated words point into .text (%d bytes of pointer operands/tables); "
                  "%d uncovered string-return switch arms (%d bytes) target a covered epilogue. "
                  "These are evidence about gaps, not additional function entries; their bytes remain `unexplained`." %
                  (image, pointers, pointers * 4, arms, arms * 10)]
        classes = collections.Counter(r["evidence"].split(":")[0] for r in extra_rows if r["image"] == image)
        lines += ["", "Supplement entry evidence for %s: %s." % (image, ", ".join(
            "%s %d" % item for item in sorted(classes.items())) or "none")]
        if image == "TextureAtlasBuilder.dll":
            lines += ["", "The largest gap begins at 0x10015022, the DxErr9 lookup's switch-table region. "
                      "Relocations identify code pointers, and many pointed-to labels are string-return arms of "
                      "the existing 0x10009202 function. They must not become separate function rows. "
                      "The supplements add import thunks, SafeSEH handlers, callable-table entries, CRT callbacks "
                      "and a byte-identical __chkstk body. "
                      "Other unassigned switch code/data remains visible; this function list is not proven complete."]
        elif image == "BF2ServerLauncher.exe":
            lines += ["", "The inspected PE header gives .text virtual size 695040, rather than 694016; "
                      "the header's virtual extent is the denominator here. "
                      "This executable has no base-relocation directory, so a zero relocated-pointer count "
                      "does not exclude embedded tables. The supplement includes 0x0049BEC0, found by "
                      "Ghidra reanalysis after the table at 0x0049BEB1..0x0049BEC0; its prologue and return "
                      "were checked with objdump starting at that entry."]
        lines += ["", "Exports, SafeSEH/EH3 entries, import jumps, CRT initialization/exit callbacks, stored function tables "
                  "and direct calls from covered instructions were checked. "
                  "Relocation targets alone are not promoted to functions: they can be jump-table labels. "
                  "Unreferenced code, further table-only targets, exception continuations, embedded data and "
                  "unrecognised padding can remain. No exhaustive function-count claim is made."]
        if image == "BF2Audio.dll":
            listed = {int(r["address"], 16) for r in rows if r["image"] == image}
            null_targets = {pe.dword(base + 4 * i) for base, n in ((0x1003A238, 29), (0x1003A2B0, 53)) for i in range(n)}
            missing = sorted(null_targets - listed)
            lines += ["", "%d code targets in the factory-established NullSound (29 slots) and NullSoundTemplate (53 slots) "
                      "tables are absent from this function inventory (%s..%s). "
                      "They do not become ties without Ghidra entries and exact body ranges; their bytes remain in the unexplained gaps. "
                      "The supplied inventory and supplements are retained, so these are additional inventory work, not additional ledger rows." % (
                          len(missing), "0x%08X" % missing[0], "0x%08X" % missing[-1])] if missing else []
    lines += ["", "## Attribution evidence", "", "Image attribution: " + __doc__.split("Image attribution: ")[1].split("\n\nStatus precedence:")[0].replace("\n", " "), "",
              "| image | evidence class | status | rows | bytes |", "|---|---|---|---:|---:|"]
    grouped = collections.defaultdict(list)
    for r in rows:
        grouped[(r["image"], r["evidence"].split(":")[0] or "unmatched", r["status"])].append(r)
    for (image, ev, st), group in sorted(grouped.items()):
        lines.append("| %s | %s | %s | %d | %d |" % (image, ev, st, len(group), sum(r["size"] for r in group)))
    lines += ["", "Library names use explicit Ghidra runtime/STL/MFC names, complete byte-identical known CRT bodies,",
              "or a function's relocated references to the DxErr9 error-name table (Direct3D, DirectDraw and DirectSound families).",
              "BF2Audio also uses identified static libogg/libvorbis blocks, guarded by the exact image fingerprint and checked Ogg tables.",
              "Additional checked evidence includes complete standard-class RTTI tables, MFC macro return wrappers,",
              "full tree-kernel instruction matches and fingerprinted, inspected STL and zlib/minizip blocks.",
              "Generic names, unverified Catch/Unwind names, FID conflicts and unverified library blocks remain open.",
              "Import thunks remain `skip` by precedence; an import caller is not thereby library code.",
              "An unidentified function remains `todo`, even inside a plausible library region.", "",
              "| library | evidence class | rows | bytes |", "|---|---|---:|---:|"]
    libs = collections.defaultdict(list)
    for r in rows:
        if r["status"] == "library":
            libs[(r["library"], r["evidence"].split(":")[0])].append(r)
    for (lib, ev), group in sorted(libs.items()):
        lines.append("| %s | %s | %d | %d |" % (lib, ev, len(group), sum(r["size"] for r in group)))
    lines += ["", "## Compiler-emitted functions", "",
              "`generated` means a compiler-created function with no separate source function, not a recovered body.",
              "The rules require actual calls passing constant bounds to the CRT initializer walker; constant exit callbacks",
              "registered by those initializers; valid EH3 unwind maps whose action has no other code/data references;",
              "or a fixed deleting-destructor instruction pattern. Scalar wrappers call the destructor, test flag bit 0,",
              "conditionally deallocate this, return this and pop the flag. The vector pattern also checks the array cookie,",
              "reverse destructor loop and separate bit-2 array arm. Unknown variants remain open.",
              "Thunk and established library classifications take precedence over compiler emission.", "",
              "| image | compiler rule | rows | bytes |", "|---|---|---:|---:|"]
    generated = collections.defaultdict(list)
    for r in rows:
        if r["status"] == "generated":
            generated[(r["image"], r["evidence"].split(":")[0])].append(r)
    for (image, rule), group in sorted(generated.items()):
        lines.append("| %s | %s | %d | %d |" % (image, rule, len(group), sum(r["size"] for r in group)))
    if key == "launcher":
        opened = [r for r in rows if r["status"] == "todo"]
        lines += ["", "After established library, compiler and jump-stub rows are excluded, the residual is %d functions (%d body bytes)." % (
            len(opened), sum(r["size"] for r in opened)),
            "This is an upper bound on application code, with low confidence as a point estimate: unidentified library/header helpers remain.",
            "It includes shared engine utilities and custom UI code. No launcher source subtree is present.",
            "MFC runtime-class/message-map macro wrappers count as library even for application classes; their handlers do not.",
            "ATL membership is not established by the present evidence; unverified COM and framework helpers remain open."]
    if key == "voip":
        lines += ["", "No voice-codec or third-party network/compression block is established by the present evidence.",
                  "The identified voice paths route opaque frames through engine socket code. Unidentified helpers remain open;",
                  "this is not a proof that no other library code is linked. DLL identities are never copied to executable addresses."]
    if key == "audio":
        lines += ["", "The exact 1.50 audio image has SHA-256 `" + hashlib.sha256(images["BF2Audio.dll"].data).hexdigest() + "`.",
                  "The identified static codec block is 0x1001D1B0..0x10037630. Its only outgoing direct calls are runtime helpers.",
                  "libogg's bitwise block (0x1001E4E0..0x1001EA50) uses the complete 33-word mask table at 0x1003F4D0;",
                  "its framing block (0x10023B50..0x10024B00) uses the complete 256-word CRC table at 0x1003FA18.",
                  "Both tables agree with upstream libogg. The surrounding libvorbis block is identified by its four header",
                  "marker references and floor/residue/mapping callback tables. These identify library membership, not a library version.",
                  "The neighboring engine platform wrappers (through 0x1001D160) and Memory.dll adapters (from 0x10037630) are excluded."]
    untied = [d for d in result["defs"] if d["file"] in expected and id(d) not in tied]
    noaddr = [d for d in result["defs"] if d["file"] in expected
              and not rl.ADDR_RE.search(d["comment"])]
    lines += ["", "## Source bodies without a function tie", "",
              "%d parsed definitions under the expected paths have no numeric address in their attached comment; "
              "%d definitions remain untied after address, export and tie-table matching." % (len(noaddr), len(untied)),
              "Counts include inline/header definitions and platform alternatives; the parser does not preprocess image defines.",
              "Sound outside SoundEngine includes host code; GameServer VoIP glue is engine code. Neither is implicitly owned by these DLLs.",
              "Shared BfMemory adapters have no default image. Launcher has no expected source subtree or matched body.",
              "Untied bodies need an image-specific entry citation or an independently verified export/string/RTTI-slot mapping.", "",
              "| source scope | definitions | no address | untied |", "|---|---:|---:|---:|"]
    for scope in [image for image, _ in IMAGES[key]] + ["shared/engine paths"]:
        scoped = [d for d in result["defs"] if d["file"] in expected
                  and (default_image(d["file"]) or "shared/engine paths") == scope]
        lines.append("| %s | %d | %d | %d |" % (scope, len(scoped),
                     sum(d in noaddr for d in scoped), sum(d in untied for d in scoped)))
    lines += ["",
              "| file | no address | untied |", "|---|---:|---:|"]
    for file in sorted({d["file"] for d in noaddr + untied}):
        lines.append("| %s | %d | %d |" % (file, sum(d["file"] == file for d in noaddr), sum(d["file"] == file for d in untied)))
    if key in IMAGES:
        def source_form(d):
            if d["file"].endswith("/Win32System.cpp"):
                text = mc.read(d["file"])
                start = text.find("#else // !_WIN32")
                if start >= 0 and d["line"] > text.count("\n", 0, start) + 1:
                    return "native platform alternative"
            if rl.CHOSEN in d["comment"] + d.get("head", "") + d["body"]:
                return "contains intentional policy/platform code"
            if d["file"].endswith((".h", ".hpp", ".inl")):
                return "inline/header definition"
            if "{anon}" in d.get("namespaces", []):
                return "local helper"
            return "untied source definition"
        forms = collections.Counter(source_form(d) for d in untied)
        lines += ["", "Source byte sizes are not measured by the C++ parser; retail bytes cannot be assigned to untied definitions.",
                  "Inline definitions, host-side code and platform alternatives are included; untied does not mean missing.", "",
                  "| source form | untied definitions | retail bytes |", "|---|---:|---|"]
        for form, count in sorted(forms.items()):
            lines.append("| %s | %d | not attributable |" % (form, count))
        lines += ["", "These forms describe the source text; helpers and inline definitions can also have original bodies.", "",
                  "| untied definition | file:line | source form |", "|---|---|---|"]
        for d in sorted(untied, key=lambda d: (d["file"], d["line"])):
            lines.append("| `%s` | %s:%d | %s |" % (signature(d).replace("|", "&#124;"), d["file"], d["line"], source_form(d)))
    lines += ["", "## Ambiguous claims (%d)" % (len(conflicts) + len(ambiguous)), "",
              "Multiple source definitions stay `todo`; no arbitrary winner is selected.", ""]
    for image, addr, locations in conflicts:
        lines.append("- %s 0x%08X: %s" % (image, addr, ", ".join(locations)))
    for r in ambiguous:
        lines.append("- %s `%s` (%s:%s): %s." % (r["address"], r["symbol"], r["file"], r["line"], r["reason"]))
    if key == "audio":
        lines += ["", "Platform alternatives with identical qualified signatures in Win32System.cpp also remain untied;",
                  "the table format does not select a preprocessor branch. Deleting-destructor wrappers are not tied to source destructors."]
    lines += ["", "## Open address ranges", "",
              "Consecutive todo/stop rows, separated by any attributed row; spans can include padding/data.", "",
              "| image | start | end (exclusive) | functions | open body bytes |", "|---|---|---|---:|---:|"]
    if key in IMAGES:
        lines[-2] += " interpretation |"
        lines[-1] += "---|"
    groups = []
    for image in images:
        group = []
        for r in [r for r in rows if r["image"] == image] + [None]:
            if r and r["status"] in ("todo", "stop"):
                group.append(r)
            elif group:
                groups.append((image, group))
                group = []
    ordered = sorted(groups, key=lambda g: (g[0], g[1][0]["address"]))
    for image, group in ordered:
        end = max(a + n for r in group for a, n in ranges[(image, int(r["address"], 16))])
        lines.append("| %s | %s | 0x%08X | %d | %d |" % (image, group[0]["address"], end, len(group), sum(r["size"] for r in group)))
        if key in IMAGES:
            # Proximity is useful queue context, never evidence of identity.
            nearby = [r for r in rows if r["image"] == image and r["file"] and r["status"] in ("done", "chosen")]
            neighbor = min(nearby, key=lambda r: abs(int(r["address"], 16) - int(group[0]["address"], 16)), default=None)
            lines[-1] += " %s%s |" % (open_context(image, int(group[0]["address"], 16), end),
                "; near `" + neighbor["file"] + "`" if neighbor else "")
    if key in IMAGES:
        lines += ["", "Untied original functions: %d rows, %d body bytes in %d address runs." % (
            sum(len(g) for _, g in groups), sum(r["size"] for _, g in groups for r in g), len(groups)),
                  "No run above has been established to be an absent source class. Many helpers can be inline/STL or compiler bodies;",
                  "they remain unidentified until independent evidence establishes that classification.",
                  "Nearby tied files give address context only; proximity does not establish a source class or library.",
                  "Run interpretations describe inspected surrounding regions, not classifications of their individual rows.",
                  "Tying the remaining engine bodies needs verified direct-call positions/argument counts or unique constants with an existing anchor.",
                  "Classifying more STL/compiler helpers needs named or byte-identical runtime evidence, not adjacency.",
                  "Untied source definitions have no attributable retail byte count; source lines and native compiled sizes are different measures."]
    recorded, comparisons = COMPARISONS[key]
    lines += ["", "## Fixed-seed identity comparison", ""]
    if comparison_digest(ties, rows) == recorded:
        lines += ["Across these six images, 30 source ties and 30 library/compiler classifications were compared with original instructions.",
                  "Python `random.Random(0x%X)` selected sorted image/address rows, stratified by image and evidence/library category." % SAMPLE_SEED,
                  "Source ties are sampled from images with available source ties; classifications include five entries per image.",
                  "The comparison checks identity/category, not full behavioural fidelity. One CRT initializer category was corrected;",
                  "all 60 final entries agree. The observations below apply only to the recorded table fingerprint.", "",
                  "| image | ties compared | classifications compared | categories corrected | remaining discrepancies |",
                  "|---|---:|---:|---:|---:|"]
        for image, (nties, nclasses, corrections) in comparisons.items():
            lines.append("| %s | %d | %d | %d | 0 |" % (image, nties, nclasses, corrections))
    else:
        lines += ["No identity-comparison counts are recorded for the current table fingerprint."]
    lines += ["", "## Regenerate", "",
              "Use a separate Ghidra project and output directory; original images remain read-only.",
              "Keep the supplied function lists; export exact ranges from a fresh analysis with matching sizes.",
              "ExportFunctions.java writes a comparison list separately; it does not replace the supplied list.", "", "```sh",
              "mkdir -p out/pe-ledger/projects out/pe-ledger/exports",
              "cp -R '<supplied-export-root>/.' out/pe-ledger/exports/"]
    for image, sub in IMAGES[key]:
        lines += ["analyzeHeadless out/pe-ledger/projects %s -import \"<game>/%s\" " % (sub, image) + chr(92),
                  "  -scriptPath tools/tracks/ghidra -postScript ExportFunctions.java out/pe-ledger/comparison/%s " % sub + chr(92),
                  "  -postScript ExportPeCoverage.java out/pe-ledger/exports/%s" % sub]
    lines += ["python3 tools/tracks/pe_ledger.py %s --export out/pe-ledger/exports --game-dir '<game>'" % key,
              "```", "", "Keep the supplied functions.tsv; exact ranges must match its entries and sizes.",
              "Supplements and their ranges are retained under this directory. To discover further entries:", "", "```sh",
              "python3 tools/tracks/pe_ledger.py %s --discover out/pe-ledger/candidates" % key,
              "# For each image, process its private project with -noanalysis and:",
              "# -postScript AddPeFunctions.java out/pe-ledger/candidates/<image-folder>/roots.tsv",
              "# -postScript ExportFunctions.java out/pe-ledger/augmented/<image-folder>",
              "# -postScript ExportPeCoverage.java out/pe-ledger/augmented/<image-folder>",
              "# Retain the entry evidence as augmented/<image-folder>/roots.tsv; repeat on augmented exports until stable.",
              "python3 tools/tracks/pe_ledger.py %s --supplement-from out/pe-ledger/augmented" % key,
              "```", ""]
    lines += ["For source identities and checked compiler classifications, export each private image after adding its supplements:", "",
              "```sh", "# -postScript ExportPeEvidence.java out/pe-evidence/<image-folder>",
              "python3 tools/tracks/pe_ties.py %s --evidence out/pe-evidence --game-dir '<game>'" % key,
              "python3 tools/tracks/pe_ledger.py %s --export out/pe-ledger/exports --evidence out/pe-evidence --game-dir '<game>'" % key,
              "python3 tools/tracks/progress.py", "```", "",
              "ties.csv contains qualified source identities and address-only evidence details. Citations and export names retain precedence.",
              "ambiguous.csv records unresolved candidates. Raw literals, instructions and incoming references stay in the private export.",
              "Evidence exports must match the original image fingerprint and x86 language.", ""]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("key", choices=tuple(IMAGES) + ("all",))
    ap.add_argument("--export", default=EXPORT)
    ap.add_argument("--game-dir", default=GAME, required=GAME is None,
                    help="folder with the original images (default: $BF2_RETAIL_GAME_DIR)")
    ap.add_argument("--output-root", default="docs/tracks")
    ap.add_argument("--evidence", type=Path, help="private ExportPeEvidence image folders for checked compiler/library rules")
    ap.add_argument("--discover", metavar="DIR", help="write strong entry candidates under DIR, without generating ledgers")
    ap.add_argument("--supplement-from", metavar="DIR", help="record additions from augmented Ghidra exports, then generate")
    args = ap.parse_args()
    signatures = runtime_signatures(args.export, args.game_dir)
    for key in IMAGES if args.key == "all" else (args.key,):
        output = Path(args.output_root) / key
        if args.discover:
            for image, sub in IMAGES[key]:
                pe = Image(Path(args.game_dir) / image)
                rs = [(int(r["address"], 16), int(r["size"]))
                      for r in read_csv(Path(args.export) / sub / "ranges.tsv", "\t")]
                listing = subprocess.run(["objdump", "-d", "-M", "intel", str(Path(args.game_dir) / image)],
                                         check=True, capture_output=True, text=True).stdout
                functions = rl.load_functions(Path(args.export) / sub / "functions.tsv")
                roots = discover(pe, rs, listing, functions)
                covered = {a for start, size in rs for a in range(start, start + size)}
                va, size, raw, _ = pe.extents[".text"]
                for pattern, reference in signatures.items():
                    off = raw
                    while True:
                        off = pe.data.find(pattern, off, raw + size)
                        if off < 0:
                            break
                        addr = va + off - raw
                        if not any(a in covered for a in range(addr, addr + len(pattern))):
                            roots[addr] = "byte-identical-runtime:" + reference
                        off += 1
                write_csv(Path(args.discover) / sub / "roots.tsv", ("address", "evidence"),
                          [dict(address="0x%08X" % a, evidence=ev) for a, ev in sorted(roots.items())], "\t")
                print("%s: %d strong entry candidates" % (image, len(roots)))
            continue
        if args.supplement_from:
            supplement(key, args.export, args.supplement_from, output)
        funcs, counts, ranges = load_inputs(key, args.export, output)
        images = {image: Image(Path(args.game_dir) / image) for image, _ in IMAGES[key]}
        rels, expected = collect_source(key)
        result = mc.analyse_ex(rels)
        previous, head = rl.load_previous(output / "ledger.csv"), rl.head_commit()
        libraries = library_evidence(funcs, images, ranges, signatures)
        compiler = (audio_compiler(images["BF2Audio.dll"], funcs["BF2Audio.dll"], ranges)
                    if key == "audio" else {})
        if args.evidence:
            import pe_compiler
            import pe_libraries
            memory = Image(Path(args.game_dir) / "Memory.dll")
            tree_signatures = pe_libraries.tree_signatures(memory,
                read_csv(args.evidence / "Memorydll/instructions.tsv", "\t"))
            for image, sub in IMAGES[key]:
                folder = args.evidence / sub
                metadata = read_csv(folder / "image.tsv", "\t")
                if metadata != [dict(image=image, language="x86:LE:32:default",
                                     sha256=hashlib.sha256(images[image].data).hexdigest())]:
                    raise ValueError("evidence image/architecture/fingerprint mismatch: " + image)
                instructions = read_csv(folder / "instructions.tsv", "\t")
                classified = pe_compiler.classify(images[image], funcs[image],
                    instructions, read_csv(folder / "incoming.tsv", "\t"))
                compiler.update({(image, a): detail for a, detail in classified.items()})
                identified = pe_libraries.classify(images[image], funcs[image], instructions, ranges)
                identified.update(pe_libraries.match_tree_signatures(funcs[image], instructions, tree_signatures))
                libraries.update({(image, a): value for a, value in identified.items()})
        if key == "audio":
            reviewed_libraries, reviewed_generated = audio_reviewed_helpers(
                images["BF2Audio.dll"], funcs["BF2Audio.dll"])
            libraries.update(reviewed_libraries)
            compiler.update(reviewed_generated)
        for image, pe in images.items():
            reviewed_libraries, reviewed_compiler = reviewed_evidence(image, pe, funcs[image], ranges)
            libraries.update(reviewed_libraries)
            compiler.update(reviewed_compiler)
        ties = read_ties(output / "ties.csv")
        rows, conflicts, tied = match_rows(funcs, result, images, previous, head, libraries, ties, compiler)
        extra_rows = read_csv(output / "extra-functions.csv") if (output / "extra-functions.csv").exists() else []
        ambiguous = read_csv(output / "ambiguous.csv") if (output / "ambiguous.csv").exists() else []
        text = summary(key, rows, counts, ranges, images, result, expected, tied, conflicts, head, extra_rows, ambiguous, ties)
        output.mkdir(parents=True, exist_ok=True)
        with open(output / "ledger.csv", "w", newline="", encoding="utf-8") as stream:
            writer = csv.DictWriter(stream, fieldnames=COLS, lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
        (output / "ledger-summary.md").write_text(text, encoding="utf-8")
        print("%s: %d rows %s" % (key, len(rows), dict(sorted(collections.Counter(r["status"] for r in rows).items()))))


if __name__ == "__main__":
    main()
