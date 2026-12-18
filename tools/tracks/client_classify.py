#!/usr/bin/env python3
"""[CHOSEN, not recovered] Classify compiler helpers and linked library bodies.

Only exact instruction, runtime table, source constant and reference evidence is
used. No address interval or neighbouring library anchor supplies a classification.
Original images and primary exports are read-only; literals remain private.
--game overrides BF2_RETAIL_GAME_DIR, the required original Windows 1.50 folder.
"""
import argparse
import ast
import collections
import csv
import hashlib
import io
from pathlib import Path
import re
import struct
import warnings

import client_ledger as client
import console_bindings as console
from input_paths import input_path, require_input
from pe_ledger import Image, CRT_NAMES, library_name

FIELDS = "image,address,body,evidence,library,via".split(",")
GENERATED = ("init-table", "exit-registration", "eh-unwind", "eh-catch-funclet", "scalar-deleting-destructor",
             "vector-deleting-destructor", "reviewed-generated")
LIBRARY = ("ghidra-runtime-name", "ghidra-library-name", "byte-identical-runtime",
           "unique-library-string", "unique-constant-table", "reviewed-body")
LIBRARIES = {"zlib-1.2.3": "zlib", "speex-1.0.5": "Speex", "GameSpy": "GameSpy",
             "TinyXML": "TinyXML", "expat": "Expat", "libogg-1.3.6": "Ogg",
             "libvorbis-1.3.7": "Vorbis", "gameswf": "gameswf", "base": "base"}


# Reviewed BF2.exe x86 1.50 compiler, macro and STL bodies. Names describe the inspected
# operations; they do not reconstruct source signatures or use address intervals.
# The hash binds every detail to the entire original image. Sizes below are the
# exact effects-export range sums (some omit bytes after misidentified noreturn
# calls); the private row decisions also retain complete objdump listings.
REVIEWED_SHA256 = "2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257"
REVIEWED_BODIES = {
    0x00482640: (72, "generated", "ServerBrowserPlayer; implicit copy constructor; copy pid, strings+4/+20, scalars+3C..48"),
    0x00482690: (341, "generated", "ServerBrowserEntry; implicit copy constructor; strings and all scalar/Boolean members in declaration order"),
    0x004827F0: (99, "library", "copy<Player>; forward stride76, string assignments and four scalar copies"),
    0x00482860: (100, "library", "copy_backward<Player>; decrement source/destination by76 before member assignment"),
    0x004828D0: (33, "library", "vector<Record>::size; null begin0, else byte difference/580"),
    0x00482950: (90, "library", "fill<Player>; stride76, assign same source into each element"),
    0x004829B0: (23, "library", "allocator<Player>::construct; null destination check, copy constructor482640"),
    0x00482A50: (86, "library", "vector<Record> allocation; zero pointer triple; max_size0x70FE3C; allocate count*580"),
    0x00482AB0: (110, "library", "uninitialized_copy<Player>; source/dest stride76, allocator construct4829B0, EH cleanup"),
    0x00482B50: (112, "library", "uninitialized-copy iterator adapter<Player>; source/dest stride76 and allocator construct4829B0"),
    0x00482CD0: (46, "library", "destroy<Player> range; stride76; strings+20 then+4"),
    0x00482D00: (109, "library", "uninitialized_fill_n<Player>; count loop and allocator construct4829B0, EH cleanup"),
    0x00482DE0: (27, "library", "uninitialized_copy<Player> adapter to482AB0"),
    0x00482E00: (29, "library", "uninitialized-copy iterator adapter<Player> to482B50"),
    0x00482EC0: (23, "library", "destroy<Player> allocator adapter to482CD0"),
    0x00482EE0: (47, "library", "uninitialized_fill_n<Player> adapter; return destination+count*76"),
    0x00482F10: (750, "library", "vector<Player> fill insert; alias-safe local copy, max_size0x35E50D7, 1.5x growth, reallocation and both tail cases"),
    0x00483250: (151, "library", "vector<Player> copy constructor; source size/76, allocation48AF70 and uninitialized copy"),
    0x00483320: (62, "library", "vector<Player> tidy; destroy and free range, zero pointer triple"),
    0x00483410: (111, "library", "vector<Player>::insert single value; save index, fill-insert1, rebase returned iterator"),
    0x00483480: (317, "generated", "ServerBrowserDetails; implicit copy constructor; strings, scalar fields and vector<Player> copy via483250"),
    0x00483680: (153, "generated", "ServerBrowserDetails; implicit destructor; player vector tidy then eight strings in reverse order"),
    0x00483720: (367, "library", "vector<Player> copy assignment; self/empty/reuse/reallocate/partly-construct branches"),
    0x004838A0: (131, "library", "vector<Player>::push_back; spare-capacity construct, else single insert"),
    0x00483930: (317, "generated", "ServerBrowserDetails; implicit copy assignment; strings and scalar fields, vector assignment483720"),
    0x00484060: (55, "library", "allocator<Record>::construct; null check, copy handle, entry482690, details483480"),
    0x00484790: (73, "library", "fill<Record>; stride580, copy handle/entry/details from same source"),
    0x004847E0: (85, "library", "copy<Record>; forward stride580, copy handle/entry/details"),
    0x00484840: (89, "library", "copy_backward<Record>; decrement by580 before assignment"),
    0x004848A0: (31, "generated", "ServerBrowserRecord; implicit destructor; details then entry"),
    0x004848C0: (116, "library", "uninitialized_copy<Record>; stride580, construct484060 and EH cleanup"),
    0x00484960: (118, "library", "uninitialized-copy iterator adapter<Record>; stride580, construct484060 and EH cleanup"),
    0x00484A00: (127, "library", "destroy<Record> range; stride580, details destructor then entry strings"),
    0x00484A80: (112, "library", "uninitialized_fill_n<Record>; count loop construct484060 and EH cleanup"),
    0x00484B20: (27, "library", "uninitialized_copy<Record> adapter to4848C0"),
    0x00484B40: (29, "library", "uninitialized-copy iterator adapter<Record> to484960"),
    0x00484B60: (23, "library", "destroy<Record> allocator adapter to484A00"),
    0x00484B80: (46, "library", "uninitialized_fill_n<Record> adapter; return destination+count*580"),
    0x00484BB0: (762, "library", "vector<Record> fill insert; alias-safe record copy, max_size0x70FE3C, 1.5x growth, reallocation and both tail cases"),
    0x00484F00: (260, "library", "vector<Record>::reserve; capacity/max_size check, allocate, copy existing range, destroy/free old range, rebase pointers"),
    0x00485020: (62, "library", "vector<Record> tidy; destroy and free range, zero pointer triple"),
    0x00485070: (114, "library", "vector<Record>::insert single value; save index, fill-insert1, rebase returned iterator"),
    0x004855E0: (389, "library", "vector<Record> copy assignment; self/empty/reuse/reallocate/partly-construct branches"),
    0x00485770: (141, "library", "vector<Record>::push_back; spare-capacity construct, else single insert"),
    0x00485E60: (138, "library", "map<string,IServerBrowser*> sentinel allocation; node size48, color+2C, isnil+2D"),
    0x00485F00: (117, "library", "map<string,IServerBrowser*> node allocation48 and constructor7F6580 with EH cleanup"),
    0x00485F90: (380, "library", "map<string,IServerBrowser*> insert/rebalance; length-error throw, child linking and red/black rotations"),
    0x00486230: (54, "library", "map<string,IServerBrowser*> subtree erase; isnil+2D, recursive right/iterated left, key string destruction/free"),
    0x00486280: (205, "library", "map<string,IServerBrowser*> unique insert; string comparisons, predecessor check, insert485F90 or existing iterator"),
    0x00486350: (415, "library", "map<string,IServerBrowser*> hinted insertion; begin/end/interior cases and fallback unique insert"),
    0x004864F0: (176, "library", "map<string,IServerBrowser*> range erase; whole-tree fast path, otherwise increment and erase"),
    0x00486650: (101, "library", "map<string,IServerBrowser*>::operator[]; lower_bound, missing-key temporary/hinted insert, return mapped field+28"),
    0x00487A60: (40, "generated", "SwiffLeaderboardRisingStarRow; implicit destructor; strings+64,+44,+24,+8 in reverse order"),
    0x00489420: (19, "library", "vector<RisingStarRow>::size; null begin0, else difference/128"),
    0x00489440: (31, "library", "vector<LeaderboardRow>::size; null begin0, else difference/80"),
    0x00489460: (31, "library", "vector<SwiffPlayerStatsRecord>::size; null begin0, else difference/3720 (signed magic multiply0x8CF008D and shift7)"),
    0x004894E0: (31, "library", "vector<ScoreRow or Player>::size; null begin0, else difference/76 (folded layout)"),
    0x00489520: (92, "generated", "SwiffLeaderboardRisingStarRow; implicit copy constructor; four strings+8,+24,+44,+64, scalars+0,+4,+40,+60"),
    0x00489580: (72, "generated", "SwiffLeaderboardScoreRow; implicit copy constructor; scalars+0,+4,+24..2C; strings+8,+30"),
    0x004895D0: (78, "generated", "SwiffLeaderboardRow; implicit copy constructor; scalars+0,+4,+24..30; strings+8,+34"),
    0x00489620: (84, "generated", "SwiffLeaderboardWeaponRow; implicit copy constructor; scalars+0,+4,+24..34; strings+8,+38"),
    0x00489680: (79, "generated", "SwiffEndOfRoundPlayer; implicit copy constructor; string+0, six ints+1C..30, three bytes+34..36"),
    0x004896D0: (31, "library", "map<int,LeaderboardCache> maximum-node walk; right links while !isnil+661"),
    0x004896F0: (30, "library", "map<int,LeaderboardCache> minimum-node walk; left links while !isnil+661"),
    0x00489710: (106, "library", "map<int,LeaderboardCache>::iterator decrement; end/left-subtree/parent cases, isnil+661"),
    0x00489780: (88, "library", "map<int,LeaderboardCache>::iterator increment; right-subtree/parent cases, isnil+661"),
    0x004897E0: (94, "library", "fill<EndOfRoundPlayer>; stride56, string, six scalar words, three bytes"),
    0x00489840: (54, "library", "fill<HostMessage>; stride36, two words and string+8"),
    0x00489880: (62, "library", "fill<RankInfo>; stride20, five word copies"),
    0x004898C0: (59, "library", "fill<ServerEntry>; stride60, two strings and size+38"),
    0x00489900: (74, "library", "copy<40-byte row>; forward stride40, three words then string+0C; element name not established by this body"),
    0x00489950: (99, "library", "copy<ScoreRow>; forward stride76, strings+8/+30 and scalars"),
    0x004899C0: (125, "library", "copy<RisingStarRow>; forward stride128, four strings and scalars"),
    0x00489A40: (105, "library", "copy<LeaderboardRow>; forward stride80, two strings and scalars"),
    0x00489AB0: (111, "library", "copy<WeaponRow>; forward stride84, two strings and scalars"),
    0x00489B20: (108, "library", "copy<EndOfRoundPlayer>; forward stride56, string/six ints/three flags"),
    0x00489B90: (68, "library", "copy<HostMessage>; forward stride36, two words then string+8"),
    0x00489BE0: (65, "library", "copy<RankInfo>; forward stride20, five word copies"),
    0x00489C30: (73, "library", "copy<ServerEntry>; forward stride60, two strings then size"),
    0x00489C80: (75, "library", "copy_backward<40-byte row>; reverse stride40, three words then string+0C; element name not established by this body"),
    0x00489CD0: (126, "library", "copy_backward<RisingStarRow>; reverse stride128 and four strings/scalars"),
    0x00489D50: (100, "library", "copy_backward<ScoreRow>; reverse stride76 and two strings/scalars"),
    0x00489DC0: (106, "library", "copy_backward<LeaderboardRow>; reverse stride80 and two strings/scalars"),
    0x00489E30: (112, "library", "copy_backward<WeaponRow>; reverse stride84 and two strings/scalars"),
    0x00489EA0: (97, "library", "copy_backward<EndOfRoundSummaryPlayer>; reverse stride76 and two strings/five ints"),
    0x00489F10: (108, "library", "copy_backward<EndOfRoundPlayer>; reverse stride56 and string/six ints/three flags"),
    0x00489F80: (69, "library", "copy_backward<HostMessage>; reverse stride36 and two words/string"),
    0x00489FD0: (65, "library", "copy_backward<RankInfo>; reverse stride20 and five word copies"),
    0x0048A020: (73, "library", "copy_backward<ServerEntry>; reverse stride60 and two strings/size"),
    0x0048A070: (89, "library", "copy_backward<SinglePlayerLevel>; reverse stride88 and index/three strings"),
    0x0048A0D0: (64, "library", "allocator<SinglePlayerLevel>::construct; null check, index and three string copy constructors"),
    0x0048A450: (86, "library", "map<int,LeaderboardCache> left rotation; parent/child rewiring, isnil+661"),
    0x0048A4B0: (90, "library", "map<int,LeaderboardCache> right rotation; parent/child rewiring, isnil+661"),
    0x0048A570: (79, "library", "map<int,RankRecord> node constructor; three links, key, value three ints and string, color+38/isnil+39"),
    0x0048A5F0: (60, "library", "fill<40-byte row>; stride40, three words then string+0C; element name not established by this body"),
    0x0048A630: (90, "library", "fill<ScoreRow>; stride76, two strings and scalars"),
    0x0048A690: (113, "library", "fill<RisingStarRow>; stride128, four strings and scalars"),
    0x0048A710: (102, "library", "fill<WeaponRow>; stride84, two strings and scalars"),
    0x0048A780: (96, "library", "fill<LeaderboardRow>; stride80, two strings and scalars"),
    0x0048A7E0: (83, "library", "fill<EndOfRoundSummaryPlayer>; stride76, two strings/five ints"),
    0x0048A840: (79, "library", "fill<SinglePlayerLevel>; stride88, index and three strings"),
    0x0048A900: (46, "library", "allocator<40-byte row>::construct; null check, three ints/string+0C; element name not established by this body"),
    0x0048A930: (23, "library", "allocator<ScoreRow>::construct ->489580"),
    0x0048A950: (23, "library", "allocator<RisingStarRow>::construct ->489520"),
    0x0048A970: (23, "library", "allocator<LeaderboardRow>::construct ->4895D0"),
    0x0048A990: (23, "library", "allocator<WeaponRow>::construct ->489620"),
    0x0048A9B0: (73, "library", "allocator<EndOfRoundSummaryPlayer>::construct; null check, two strings/five ints"),
    0x0048AA00: (23, "library", "allocator<EndOfRoundPlayer>::construct ->489680"),
    0x0048AA20: (40, "library", "allocator<HostMessage>::construct; null check, two ints and string+8"),
    0x0048AA50: (45, "library", "allocator<RankInfo>::construct; null check, five scalar words"),
    0x0048AA80: (49, "library", "allocator<ServerEntry>::construct; null check, two strings and size"),
    0x0048AAF0: (74, "library", "mismatch<string> range; compare strings, advance pair until first mismatch/end, return iterator pair"),
    0x0048AB40: (110, "library", "uninitialized_copy<string>; stride28, allocator construct433450, EH cleanup"),
    0x0048ABE0: (107, "library", "uninitialized_copy<RankInfo>; stride20, construct48AA50, EH cleanup"),
    0x0048AC60: (110, "library", "uninitialized_copy<SinglePlayerLevel>; stride88, construct48A0D0, EH cleanup"),
    0x0048AD00: (109, "library", "uninitialized-copy iterator adapter<string>; stride28, construct433450, EH cleanup"),
    0x0048AEC0: (83, "library", "vector<40-byte row> allocation; zero triple, max_size0x6666666, allocate count*40; element name not exposed here"),
    0x0048AF20: (79, "library", "vector<RisingStarRow> allocation; zero triple, max_size0x1FFFFFF, allocate count*128"),
    0x0048AF70: (87, "library", "vector<ScoreRow or Player> allocation; zero triple, max_size0x35E50D7, allocate count*76"),
    0x0048AFD0: (80, "library", "vector<LeaderboardRow> allocation; zero triple, max_size0x3333333, allocate count*80"),
    0x0048B020: (91, "library", "vector<WeaponRow> allocation; zero triple, max_size0x30C30C3, allocate count*84"),
    0x0048B0E0: (85, "library", "vector<ServerEntry> allocation; zero triple, max_size0x4444444, allocate count*60"),
    0x0048B140: (147, "library", "map<int,LeaderboardCache> sentinel allocation; size1636, color+660/isnil+661"),
    0x0048B1F0: (138, "library", "map<int,RankRecord> sentinel allocation; size60, color+38/isnil+39"),
    0x0048B290: (117, "library", "map<int,RankRecord> node allocation60 then constructor48A570, EH cleanup"),
    0x0048B360: (109, "library", "uninitialized_fill_n<string>; count loop, stride28, construct433450, EH cleanup"),
    0x0048B3F0: (104, "library", "uninitialized_fill_n<RankInfo>; count loop, stride20, construct48AA50, EH cleanup"),
    0x0048B470: (109, "library", "uninitialized_fill_n<SinglePlayerLevel>; count loop, stride88, construct48A0D0, EH cleanup"),
    0x0048B510: (55, "library", "destroy<SinglePlayerLevel> range; stride88, string destructors+3C,+20,+4"),
    0x0048B550: (19, "library", "allocator<40-byte row>::destroy; string+0C; element name not exposed here"),
    0x0048B570: (30, "library", "allocator<ScoreRow>::destroy; strings+30,+8"),
    0x0048B590: (48, "library", "allocator<RisingStarRow>::destroy; strings+64,+44,+24,+8"),
    0x0048B5C0: (30, "library", "allocator<LeaderboardRow>::destroy; strings+34,+8"),
    0x0048B5E0: (30, "library", "allocator<WeaponRow>::destroy; strings+38,+8"),
    0x0048B600: (110, "library", "uninitialized_copy<40-byte row>; stride40, construct48A900, EH cleanup"),
    0x0048B6A0: (110, "library", "uninitialized_copy<ScoreRow>; stride76, construct48A930, EH cleanup"),
    0x0048B740: (116, "library", "uninitialized_copy<RisingStarRow>; stride128, construct48A950, EH cleanup"),
    0x0048B7E0: (110, "library", "uninitialized_copy<WeaponRow>; stride84, construct48A990, EH cleanup"),
    0x0048B880: (110, "library", "uninitialized_copy<LeaderboardRow>; stride80, construct48A970, EH cleanup"),
    0x0048B920: (110, "library", "uninitialized_copy<EndOfRoundPlayer>; stride56, construct48AA00, EH cleanup"),
    0x0048B9C0: (110, "library", "uninitialized_copy<ServerEntry>; stride60, construct48AA80, EH cleanup"),
    0x0048BA60: (118, "library", "uninitialized-copy iterator adapter<RisingStarRow>; stride128, construct48A950"),
    0x0048BB00: (112, "library", "uninitialized-copy iterator adapter<ScoreRow>; stride76, construct48A930"),
    0x0048BBA0: (112, "library", "uninitialized-copy iterator adapter<WeaponRow>; stride84, construct48A990"),
    0x0048BC40: (112, "library", "uninitialized-copy iterator adapter<LeaderboardRow>; stride80, construct48A970"),
    0x0048BCE0: (110, "library", "uninitialized_copy<EndOfRoundSummaryPlayer>; stride76, construct48A9B0"),
    0x0048BD80: (110, "library", "uninitialized_copy<HostMessage>; stride36, construct48AA20"),
    0x0048BE20: (110, "library", "uninitialized_copy<StringIntEntry>; stride32, construct5948B0"),
    0x0048BEC0: (112, "library", "uninitialized-copy iterator adapter<40-byte row>; stride40, construct48A900"),
    0x0048C090: (110, "library", "map<int,LeaderboardCache>::find; signed key lower bound and equality; isnil+661"),
    0x0048C100: (98, "library", "map<int,RankRecord>::find; signed key lower bound and equality; isnil+39"),
    0x0048C170: (380, "library", "map<int,RankRecord> insert/rebalance; max_size0x5D1745B; link/recolor/rotations; length-error throw"),
    0x0048C2F0: (136, "library", "vector<string> equality; equal sizes and mismatch48AAF0 reaches end"),
    0x0048C380: (27, "library", "uninitialized_copy<string> adapter ->48AB40"),
    0x0048C3A0: (27, "library", "uninitialized_copy<RankInfo> adapter ->48ABE0"),
    0x0048C3C0: (27, "library", "uninitialized_copy<SinglePlayerLevel> adapter ->48AC60"),
    0x0048C3E0: (29, "library", "uninitialized-copy iterator adapter<string> ->48AD00"),
    0x0048C400: (109, "library", "uninitialized_fill_n<40-byte row>; stride40, construct48A900, EH cleanup"),
    0x0048C4A0: (67, "library", "destroy<RisingStarRow> range; stride128, strings+64,+44,+24,+8"),
    0x0048C4F0: (112, "library", "uninitialized_fill_n<RisingStarRow>; stride128, construct48A950"),
    0x0048C590: (46, "library", "destroy<ScoreRow> range; stride76, strings+30,+8"),
    0x0048C5C0: (109, "library", "uninitialized_fill_n<ScoreRow>; stride76, construct48A930"),
    0x0048C660: (46, "library", "destroy<LeaderboardRow> range; stride80, strings+34,+8"),
    0x0048C690: (109, "library", "uninitialized_fill_n<LeaderboardRow>; stride80, construct48A970"),
    0x0048C730: (46, "library", "destroy<WeaponRow> range; stride84, strings+38,+8"),
    0x0048C760: (109, "library", "uninitialized_fill_n<WeaponRow>; stride84, construct48A990"),
    0x0048C800: (109, "library", "uninitialized_fill_n<EndOfRoundSummaryPlayer>; stride76, construct48A9B0"),
    0x0048C8A0: (109, "library", "uninitialized_fill_n<EndOfRoundPlayer>; stride56, construct48AA00"),
    0x0048C930: (109, "library", "uninitialized_fill_n<HostMessage>; stride36, construct48AA20"),
    0x0048C9D0: (109, "library", "uninitialized_fill_n<StringIntEntry>; stride32, construct5948B0"),
    0x0048CA60: (109, "library", "uninitialized_fill_n<ServerEntry>; stride60, construct48AA80"),
    0x0048D150: (47, "library", "uninitialized_fill_n<string> adapter ->48B360; destination+count*28"),
    0x0048D180: (41, "library", "uninitialized_fill_n<RankInfo> adapter ->48B3F0; destination+count*20"),
    0x0048D1B0: (47, "library", "uninitialized_fill_n<SinglePlayerLevel> adapter ->48B470; destination+count*88"),
    0x0048D4F0: (654, "library", "vector<RankInfo> fill insert; local five-word alias copy, max_size0xCCCCCCC,1.5x growth,reallocation/both tail cases"),
    0x0048D7A0: (181, "library", "map<int,RankRecord> unique insertion; signed key comparisons, predecessor check, insert48C170 or existing"),
    0x0048D860: (153, "library", "vector<string> copy constructor; allocation405680 and uninitialized copy48C3E0"),
    0x0048D910: (621, "library", "map<int,RankRecord> erase; invalid-iterator throw, successor transplant, red/black repair, string destroy/free"),
    0x0048DBB0: (23, "library", "destroy<SinglePlayerLevel> allocator adapter ->48B510"),
    0x0048DBD0: (54, "library", "map<int,RankRecord> subtree erase; isnil+39, recursive right/iterated left, string+1C destroy/free"),
    0x0048DC20: (27, "library", "uninitialized_copy<40-byte row> adapter ->48B600"),
    0x0048DC40: (27, "library", "uninitialized_copy<RisingStarRow> adapter ->48B740"),
    0x0048DC60: (27, "library", "uninitialized_copy<ScoreRow> adapter ->48B6A0"),
    0x0048DC80: (27, "library", "uninitialized_copy<WeaponRow> adapter ->48B7E0"),
    0x0048DCA0: (27, "library", "uninitialized_copy<LeaderboardRow> adapter ->48B880"),
    0x0048DCC0: (27, "library", "uninitialized_copy<EndOfRoundPlayer> adapter ->48B920"),
    0x0048DCE0: (27, "library", "uninitialized_copy<ServerEntry> adapter ->48B9C0"),
    0x0048DD00: (29, "library", "uninitialized-copy iterator adapter<RisingStarRow> ->48BA60"),
    0x0048DD20: (29, "library", "uninitialized-copy iterator adapter<ScoreRow> ->48BB00"),
    0x0048DD40: (29, "library", "uninitialized-copy iterator adapter<WeaponRow> ->48BBA0"),
    0x0048DD60: (29, "library", "uninitialized-copy iterator adapter<LeaderboardRow> ->48BC40"),
    0x0048DD80: (27, "library", "uninitialized_copy<EndOfRoundSummaryPlayer> adapter ->48BCE0"),
    0x0048DDA0: (27, "library", "uninitialized_copy<HostMessage> adapter ->48BD80"),
    0x0048DDC0: (27, "library", "uninitialized_copy<StringIntEntry> adapter ->48BE20"),
    0x0048DDE0: (29, "library", "uninitialized-copy iterator adapter<MapStatsRow> ->48BEC0"),
    0x0048DEE0: (38, "library", "destroy<MapStatsRow> range; stride40,string+0C"),
    0x0048DF10: (58, "library", "vector<MapStatsRow> tidy; destroy strings stride40, free, zero pointer triple"),
    0x0048DF50: (41, "library", "uninitialized_fill_n<MapStatsRow> adapter ->48C400; destination+count*40"),
    0x0048DF80: (47, "library", "uninitialized_fill_n<ScoreRow> adapter ->48C5C0; destination+count*76"),
    0x0048DFB0: (23, "library", "destroy<RisingStarRow> allocator adapter ->48C4A0"),
    0x0048DFD0: (62, "library", "vector<RisingStarRow> tidy; destroy48C4A0/free/zero pointer triple"),
    0x0048E020: (42, "library", "uninitialized_fill_n<RisingStarRow> adapter ->48C4F0; destination+count*128"),
    0x0048E050: (23, "library", "destroy<ScoreRow> allocator adapter ->48C590"),
    0x0048E070: (23, "library", "destroy<WeaponRow> allocator adapter ->48C730"),
    0x0048E090: (50, "library", "uninitialized_fill_n<WeaponRow> adapter ->48C760; destination+count*84"),
    0x0048E0D0: (23, "library", "destroy<LeaderboardRow> allocator adapter ->48C660"),
    0x0048E0F0: (43, "library", "uninitialized_fill_n<LeaderboardRow> adapter ->48C690; destination+count*80"),
    0x0048E120: (115, "library", "vector<string>::insert single; save element index, fill-insert1 via48D1E0,rebase returned iterator"),
    0x0048E1A0: (59, "library", "vector<string> tidy; destroy stride28/free/zero pointer triple"),
    0x0048E1E0: (47, "library", "uninitialized_fill_n<EndOfRoundSummaryPlayer> adapter ->48C800; destination+count*76"),
    0x0048E210: (37, "library", "destroy<EndOfRoundPlayer> range; stride56,string+0"),
    0x0048E240: (57, "library", "vector<EndOfRoundPlayer> tidy; string destroy/free/zero pointer triple"),
    0x0048E280: (47, "library", "uninitialized_fill_n<EndOfRoundPlayer> adapter ->48C8A0; destination+count*56"),
    0x0048E2E0: (58, "library", "vector<HostMessage> tidy; string+8,stride36/free/zero pointer triple"),
    0x0048E320: (41, "library", "uninitialized_fill_n<HostMessage> adapter ->48C930; destination+count*36"),
    0x0048E350: (105, "library", "vector<RankInfo>::insert single; save index,fill-insert1 via48D4F0,rebase iterator"),
    0x0048E3C0: (341, "library", "map<int,RankRecord> hinted insert; empty/begin/end/interior cases,signed comparisons,fallback unique insert48D7A0"),
    0x0048E520: (42, "library", "uninitialized_fill_n<StringIntEntry> adapter ->48C9D0; destination+count*32"),
    0x0048E550: (46, "library", "destroy<ServerEntry> range; stride60,string+1C then+0"),
    0x0048E580: (45, "library", "uninitialized_fill_n<ServerEntry> adapter ->48CA60; destination+count*60"),
    0x0048E5B0: (681, "library", "vector<MapStatsRow> fill insert; local alias-safe copy,zero count/max_size6666666,1.5x growth,reallocate or both in-place tail cases"),
    0x0048E8B0: (151, "library", "vector<ScoreRow> copy constructor; size/76,allocate48AF70,copy48DD20"),
    0x0048E960: (750, "library", "vector<ScoreRow> fill insert; local copy,max_size35E50D7,1.5x growth and both tail cases"),
    0x0048ECA0: (141, "library", "vector<RisingStarRow> copy constructor; size/128,allocate48AF20,copy48DD00"),
    0x0048ED40: (602, "library", "vector<RisingStarRow> fill insert; local copy,max_size1FFFFFF,1.5x growth and both tail cases"),
    0x0048EFF0: (151, "library", "vector<ScoreRow> copy constructor; size/76,allocate48AF70,copy48DD20"),
    0x0048F0A0: (750, "library", "vector<ScoreRow> fill insert; local copy,max_size35E50D7,1.5x growth and both tail cases"),
    0x0048F3E0: (151, "library", "vector<ScoreRow> copy constructor; size/76,allocate48AF70,copy48DD20"),
    0x0048F490: (750, "library", "vector<ScoreRow> fill insert; local copy,max_size35E50D7,1.5x growth and both tail cases"),
    0x0048F7D0: (151, "library", "vector<LeaderboardRow> copy constructor; size/80,allocate48AFD0,copy48DD60"),
    0x0048F880: (744, "library", "vector<LeaderboardRow> fill insert; local copy,max_size3333333,1.5x growth and both tail cases"),
    0x0048FBC0: (151, "library", "vector<LeaderboardRow> copy constructor; size/80,allocate48AFD0,copy48DD60"),
    0x0048FC70: (744, "library", "vector<LeaderboardRow> fill insert; local copy,max_size3333333,1.5x growth and both tail cases"),
    0x0048FFB0: (151, "library", "vector<WeaponRow> copy constructor; size/84,allocate48B020,copy48DD40"),
    0x00490060: (716, "library", "vector<WeaponRow> fill insert; local copy,max_size30C30C3,1.5x growth and both tail cases"),
    0x00490390: (151, "library", "vector<LeaderboardRow> copy constructor; size/80,allocate48AFD0,copy48DD60"),
    0x00490440: (744, "library", "vector<LeaderboardRow> fill insert; local copy,max_size3333333,1.5x growth and both tail cases"),
    0x00490780: (760, "library", "vector<EndOfRoundPlayer> fill insert; local string/six ints/three flags,max_size4924924,1.5x growth and both tail cases"),
    0x00490AD0: (669, "library", "vector<HostMessage> fill insert; local two ints/string,max_size71C71C7,1.5x growth and both tail cases"),
    0x00490DC0: (557, "library", "vector<StringIntEntry> fill insert; local string/int,max_size7FFFFFF,1.5x growth and both tail cases"),
    0x00491040: (725, "library", "vector<ServerEntry> fill insert; local two strings/int,max_size4444444,1.5x growth and both tail cases"),
    0x00491370: (760, "library", "vector<SinglePlayerLevel> fill insert; local index/three strings,max_size2E8BA2E,1.5x growth and both tail cases"),
    0x004916C0: (151, "library", "vector<MapStatsRow> copy constructor; size/40,allocate48AEC0,copy48DDE0"),
    0x00491770: (46, "library", "destroy<EndOfRoundSummaryPlayer> range; stride76,two strings+1C then+0"),
    0x00491B30: (62, "library", "vector<ScoreRow> tidy; destroy48C590/free/zero pointer triple"),
    0x00491B80: (62, "library", "vector<LeaderboardRow> tidy; destroy48C660/free/zero pointer triple"),
    0x00491BD0: (62, "library", "vector<WeaponRow> tidy; destroy48C730/free/zero pointer triple"),
    0x00491C20: (387, "library", "vector<string> assignment; self/empty,shorter source,reallocate,construct remaining elements"),
    0x00491DB0: (138, "library", "vector<string>::push_back; spare construct48B360,else insert48E120"),
    0x00491E40: (72, "library", "vector<HostMessage>::erase; forward copy49B90,destroy tail,return erased position"),
    0x00491E90: (131, "library", "vector<RankInfo>::push_back; spare construct48B3F0,else insert48E350"),
    0x00491F20: (165, "library", "map<int,RankRecord>::operator[]; signed lower_bound,default record,hinted insert,return mapped field+10"),
    0x00491FD0: (80, "library", "vector<ServerEntry>::erase; copy48C30,destroy both trailing strings,decrement end,return erased position"),
    0x00492020: (54, "library", "vector<ServerEntry> tidy; destroy48E550/free/zero pointer triple"),
    0x00492060: (105, "library", "vector<MapStatsRow>::insert single; save index,fill-insert48E5B0,rebase iterator"),
    0x004920D0: (111, "library", "vector<ScoreRow>::insert single ->48E960"),
    0x00492140: (111, "library", "vector<ScoreRow>::insert single ->48F0A0"),
    0x004921B0: (111, "library", "vector<ScoreRow>::insert single ->48F490"),
    0x00492220: (105, "library", "vector<LeaderboardRow>::insert single ->48F880"),
    0x00492290: (105, "library", "vector<LeaderboardRow>::insert single ->48FC70"),
    0x00492300: (114, "library", "vector<WeaponRow>::insert single ->490060"),
    0x00492380: (105, "library", "vector<LeaderboardRow>::insert single ->490440"),
    0x004923F0: (115, "library", "vector<EndOfRoundPlayer>::insert single ->490780"),
    0x00492470: (105, "library", "vector<HostMessage>::insert single ->490AD0"),
    0x004924E0: (113, "library", "vector<ServerEntry>::insert single ->491040"),
    0x00492560: (111, "library", "vector<SinglePlayerLevel>::insert single ->491370"),
    0x004925D0: (730, "library", "vector<EndOfRoundSummaryPlayer> fill insert; local two strings/five ints,max_size35E50D7,1.5x growth and both tail cases"),
    0x00492900: (176, "library", "map<int,RankRecord> erase range; whole-tree fast path,otherwise increment/erase49D910"),
    0x004929C0: (1187, "generated", "SwiffPlayerStatsRecord; implicit copy constructor; scalar/string members,19 weapons/10 armies/7 kits/13 vehicles and maps vector in declaration order"),
    0x00492E90: (33, "library", "allocator<MenuEvent>::construct; null destination check,copy type,vector<string> copy48D860"),
    0x004930C0: (76, "generated", "SwiffLeaderboardGroup<ScoreRow>; implicit destructor; vector<ScoreRow> tidy then updated string+4"),
    0x00493110: (76, "generated", "SwiffLeaderboardGroup<RisingStarRow>; implicit destructor; vector<RisingStarRow> tidy then updated string+4"),
    0x00493160: (76, "generated", "SwiffLeaderboardGroup<LeaderboardRow>; implicit destructor; vector<LeaderboardRow> tidy then updated string+4"),
    0x00493EB0: (367, "generated", "SwiffPlayerStatsRecord; implicit destructor; maps vector first,strings and arrays reverse declaration order"),
    0x00494680: (373, "library", "vector<MapStatsRow> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x00494800: (131, "library", "vector<MapStatsRow>::push_back; spare construct48C400,else insert492060"),
    0x00494890: (131, "library", "vector<ScoreRow>::push_back; spare construct48C5C0,else insert4920D0"),
    0x00494920: (335, "library", "vector<RisingStarRow> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x00494A80: (103, "library", "vector<RisingStarRow>::push_back; spare construct48C4F0,else fill-insert48ED40"),
    0x00494AF0: (367, "library", "vector<ScoreRow> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x00494C70: (131, "library", "vector<ScoreRow>::push_back; spare construct48C5C0,else insert492140"),
    0x00494D00: (131, "library", "vector<ScoreRow>::push_back; spare construct48C5C0,else insert4921B0"),
    0x00494D90: (131, "library", "vector<LeaderboardRow>::push_back; spare construct48C690,else insert492220"),
    0x00494E20: (131, "library", "vector<LeaderboardRow>::push_back; spare construct48C690,else insert492290"),
    0x00494EB0: (390, "library", "vector<WeaponRow> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x00495040: (131, "library", "vector<WeaponRow>::push_back; spare construct48C760,else insert492300"),
    0x004950D0: (402, "library", "vector<LeaderboardRow> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x00495270: (131, "library", "vector<LeaderboardRow>::push_back; spare construct48C690,else insert492380"),
    0x00495300: (388, "library", "vector<EndOfRoundPlayer> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x00495490: (138, "library", "vector<EndOfRoundPlayer>::push_back; spare construct48C8A0,else insert4923F0"),
    0x00495520: (131, "library", "vector<HostMessage>::push_back; spare construct48C930,else insert492470"),
    0x004955B0: (100, "library", "vector<StringIntEntry>::push_back; spare construct48C9D0,else fill-insert490DC0"),
    0x00495620: (384, "library", "vector<ServerEntry> assignment; self/empty,shorter source,reallocate,construct remainder"),
    0x004957B0: (138, "library", "vector<ServerEntry>::push_back; spare construct48CA60,else insert4924E0"),
    0x00495840: (131, "library", "vector<SinglePlayerLevel>::push_back; spare construct48B470,else insert492560"),
    0x004958F0: (111, "library", "vector<EndOfRoundSummaryPlayer>::insert single ->4925D0"),
    0x00495960: (538, "generated", "SwiffLeaderboardCache; implicit copy constructor; five top groups,7 kits,12 weapons,7 vehicles and position+64C"),
    0x00495B80: (47, "library", "fill<MenuEvent>; stride20,type then vector<string> assignment491C20"),
    0x00495BB0: (62, "library", "copy_backward<MenuEvent>; reverse stride20,type then vector<string> assignment491C20"),
    0x00495BF0: (23, "library", "allocator<PlayerStatsRecord>::construct; null check,copy constructor4929C0"),
    0x00495DD0: (344, "generated", "SwiffLeaderboardCache; implicit destructor; reverse31 groups,each rows vector then updated string"),
    0x00496620: (1165, "generated", "SwiffPlayerStatsRecord; implicit copy assignment; every scalar/string,19/10/7/13 arrays,maps vector and timestamp/trailing fields"),
    0x00497710: (131, "library", "vector<EndOfRoundSummaryPlayer>::push_back; spare construct48C800,else insert4958F0"),
    0x004977F0: (42, "library", "fill<PlayerStatsRecord>; stride3720,assignment496620"),
    0x00497820: (59, "library", "copy_backward<PlayerStatsRecord>; reverse stride3720,assignment496620"),
    0x00497860: (73, "generated", "MenuEvent; implicit destructor; vector<string> cleanup at+4"),
    0x004978B0: (39, "library", "allocator<24-byte row>::construct; null check,two words then vector copy4787F0; owner not established by this helper"),
    0x004978E0: (110, "library", "uninitialized_copy<MenuEvent>; stride20,allocator492E90,EH cleanup"),
    0x00497AF0: (373, "generated", "SwiffEndOfRoundInfo; implicit destructor; reverse11 awards,7 vehicles,7 kits,3 top players,2 teams,mode/map strings"),
    0x00497C80: (526, "generated", "SwiffLeaderboardCache; implicit assignment; five top groups,7 kits,12 weapons,7 vehicles and final position"),
    0x004982D0: (66, "library", "map<int,LeaderboardCache> node constructor; links,key,value copy495960,color+660/isnil+661"),
    0x00498320: (53, "library", "fill<24-byte row>; stride24,two words then vector assignment479210; owner not established here"),
    0x00498360: (95, "library", "destroy<MenuEvent> range; stride20,each vector<string> strings destroyed/free/zero"),
    0x004983C0: (109, "library", "uninitialized_fill_n<MenuEvent>; stride20,allocator492E90,EH cleanup"),
    0x00498460: (68, "library", "copy_backward<24-byte row>; reverse stride24,two words and vector assignment479210"),
    0x004984B0: (116, "library", "uninitialized_copy<PlayerStatsRecord>; stride3720,allocator495BF0,EH cleanup"),
    0x00498EA0: (602, "generated", "SwiffEndOfRoundInfo; implicit assignment; two leading strings/scalars,2 teams,3 top players,7 kit/7 vehicle high scores,11 awards,trailing float/int"),
    0x00499140: (120, "library", "map<int,LeaderboardCache> node allocation0x664,constructor4982D0,EH delete cleanup"),
    0x004991D0: (27, "library", "uninitialized_copy<MenuEvent> adapter ->4978E0"),
    0x004991F0: (112, "library", "uninitialized_fill_n<PlayerStatsRecord>; stride3720,allocator495BF0,EH cleanup"),
    0x00499290: (65, "generated", "24-byte row; implicit destructor; vector at+8 tidy via4753D0,free/zero pointer triple; enclosing type not established"),
    0x004992E0: (110, "library", "uninitialized_copy<24-byte row>; stride24,allocator4978B0,EH cleanup"),
    0x0049BC30: (23, "library", "destroy<MenuEvent> allocator adapter ->498360"),
    0x0049BC50: (41, "library", "uninitialized_fill_n<MenuEvent> adapter ->4983C0; destination+count*20"),
    0x0049BC80: (701, "library", "vector<MenuEvent> fill insert; alias-safe type/vector copy,max_sizeCCCCCCC,1.5x growth,both tail cases"),
    0x0049BF90: (413, "library", "map<int,LeaderboardCache> insert/rebalance; max_size28744C,node constructor499140,red/black rotations48A450/48A4B0"),
    0x0049C130: (760, "library", "map<int,LeaderboardCache>::erase; invalid-iterator throw,successor transplant,red/black repair,destroy/free node"),
    0x0049C450: (27, "library", "uninitialized_copy<PlayerStatsRecord> adapter ->4984B0"),
    0x0049C470: (109, "library", "uninitialized_fill_n<24-byte row>; stride24,allocator4978B0,EH cleanup"),
    0x0049C510: (78, "library", "destroy<24-byte row> range; stride24,vector at+8 cleanup/free/zero"),
    0x0049C570: (69, "library", "vector<MenuEvent>::pop_back; nonempty guard,destroy last and decrement end20"),
    0x0049C5C0: (105, "library", "vector<MenuEvent>::insert single; saved index,fill-insert49BC80,rebase iterator"),
    0x0049C630: (54, "library", "uninitialized_fill_n<PlayerStatsRecord> adapter ->4991F0; destination+count*3720"),
    0x0049C670: (56, "library", "map<int,LeaderboardCache> subtree erase; isnil+661,recursive right/iterative left,value destructor495DD0/free"),
    0x0049C6C0: (39, "library", "destroy<PlayerStatsRecord> range; stride3720,destructor493EB0"),
    0x0049C6F0: (706, "library", "vector<PlayerStatsRecord> fill insert; local copy,max_size119E01,1.5x growth,reallocate and both tail cases"),
    0x0049CA10: (186, "library", "map<int,LeaderboardCache> unique insert; signed key search,predecessor comparison,insert49BF90 or existing iterator"),
    0x0049CAD0: (27, "library", "uninitialized_copy<24-byte row> adapter ->4992E0"),
    0x0049CB70: (131, "library", "vector<MenuEvent>::push_back; spare construct4983C0,else insert49C5C0"),
    0x0049CC00: (118, "library", "vector<PlayerStatsRecord>::insert single ->49C6F0; saved index,rebase returned iterator"),
    0x0049CC80: (59, "library", "vector<PlayerStatsRecord> tidy; destroy stride3720,free,zero pointers"),
    0x0049CCD0: (347, "library", "map<int,LeaderboardCache> hinted insertion; empty/begin/end/interior cases,fallback49CA10"),
    0x0049CE30: (41, "library", "uninitialized_fill_n<24-byte row> adapter ->49C470; destination+count*24"),
    0x0049CE60: (121, "library", "map<int,LeaderboardCache> range erase; whole-tree fast path or per-node increment/erase"),
    0x0049CEE0: (23, "library", "destroy<24-byte row> allocator adapter ->49C510"),
    0x0049CF00: (699, "library", "vector<24-byte row> fill insert; local two words/vector,max_sizeAAAAAAA,1.5x growth,both in-place tail cases"),
    0x0049D2B0: (134, "library", "vector<PlayerStatsRecord>::push_back; spare construct4991F0,else insert49CC00"),
    0x0049D340: (157, "library", "map<int,LeaderboardCache>::operator[]; lower_bound,default cache,hinted insert49CCD0,return mapped value+10"),
    0x0049D3E0: (105, "library", "vector<24-byte row>::insert single ->49CF00; saved index,rebase iterator"),
    0x004A2020: (131, "library", "vector<24-byte row>::push_back; spare construct49C470,else insert49D3E0"),
    0x004A36B0: (45, "generated", "MainMenuLogic; scalar deleting destructor; vptr8A2898,deactivate4A2B90,string+1C,conditional flag1 delete"),
    0x004A3CC0: (45, "generated", "BetweenRoundsLogic; scalar deleting destructor; vptr8A29E8,deactivate4A3A60,string+1C,conditional flag1 delete"),
    0x004A40D0: (45, "generated", "EndOfRoundLogic; scalar deleting destructor; vptr8A2AF8,deactivate4A3FF0,string+1C,conditional flag1 delete"),
    0x004A4590: (97, "generated", "LoadGameLogic; scalar deleting destructor; vptr8A2C08,inlined deactivate,string+1C,conditional flag1 delete"),
    0x004A4CD0: (33, "library", "vector<60-byte row>::size; null begin0,else byte difference/60 (shared layout with ServerEntry and OnlineProfileEntry)"),
    0x004A4D00: (66, "library", "fill<OnlineProfileEntry>; stride60,profileId and two strings+4/+20"),
    0x004A4D50: (76, "library", "copy_backward<OnlineProfileEntry>; reverse stride60,profileId and two strings+4/+20"),
    0x004A5070: (51, "library", "allocator<OnlineProfileEntry>::construct; null check,profileId and two string copies"),
    0x004A5320: (30, "generated", "OnlineProfileEntry; implicit destructor; strings+20 then+4"),
    0x004A5340: (110, "library", "uninitialized_copy<OnlineProfileEntry>; stride60,allocator4A5070,EH cleanup"),
    0x004A53E0: (109, "library", "uninitialized_fill_n<OnlineProfileEntry>; stride60,allocator4A5070,EH cleanup"),
    0x004A5480: (46, "library", "destroy<OnlineProfileEntry> range; stride60,strings+20 then+4"),
    0x004A56D0: (27, "library", "uninitialized_copy<OnlineProfileEntry> adapter ->4A5340"),
    0x004A56F0: (45, "library", "uninitialized_fill_n<OnlineProfileEntry> adapter ->4A53E0; destination+count*60"),
    0x004A5720: (23, "library", "destroy<OnlineProfileEntry> allocator adapter ->4A5480"),
    0x004A5740: (730, "library", "vector<OnlineProfileEntry> fill insert; local profileId/two strings,max_size4444444,1.5x growth,both tail cases"),
    0x004A5B00: (113, "library", "vector<OnlineProfileEntry>::insert single; saved index,fill-insert4A5740,rebase iterator"),
    0x004A5C80: (62, "library", "vector<OnlineProfileEntry> tidy; destroy4A5480,free,zero pointer triple"),
    0x004A5CD0: (138, "library", "vector<OnlineProfileEntry>::push_back; spare construct4A53E0,else insert4A5B00"),
    0x004A5F00: (93, "generated", "OnlineProfile; implicit destructor; uniqueNick+4C,entries vector+38,password+1C,email+0"),
    0x004A71A0: (70, "generated", "ProfileManager; scalar deleting destructor; optional current record deleted first,string+24,vector+10,flag1 optional owner delete; no GP logout"),
    0x004A75C0: (61, "generated", "ProfileInformation; implicit destructor; reverse six strings+90..4"),
    0x004A7DD0: (33, "library", "vector<LocalDemoBookmark>::size; null begin0,else difference/112"),
    0x004A7E00: (31, "library", "vector<LocalProfile>::size; null begin0,else difference/176"),
    0x004A7E20: (120, "generated", "LocalProfile; implicit copy constructor; six strings then float+A8 and int+AC"),
    0x004A7EA0: (120, "generated", "LocalProfile; implicit copy assignment; six strings then float+A8 and int+AC"),
    0x004A7F20: (93, "library", "copy<LocalDemoBookmark>; forward stride112,four string assignments"),
    0x004A7F80: (59, "library", "copy<LocalProfile>; forward stride176,assignment4A7EA0"),
    0x004A7FC0: (93, "library", "copy_backward<LocalDemoBookmark>; reverse stride112,four string assignments"),
    0x004A8020: (59, "library", "copy_backward<LocalProfile>; reverse stride176,assignment4A7EA0"),
    0x004A8060: (81, "generated", "LocalProfile; scalar deleting destructor; six reverse string destructions,optional flag1 delete"),
    0x004A8880: (84, "library", "fill<LocalDemoBookmark>; stride112,four string assignments"),
    0x004A88E0: (42, "library", "fill<LocalProfile>; stride176,assignment4A7EA0"),
    0x004A8910: (69, "library", "allocator<LocalDemoBookmark>::construct; null check,four string copy constructors"),
    0x004A8960: (23, "library", "allocator<LocalProfile>::construct; null check,copy4A7E20"),
    0x004A9490: (86, "library", "vector<LocalProfile> allocation; zero pointers,count0 refuses,max_size1745D17,allocate count*176"),
    0x004A94F0: (68, "generated", "LocalProfile; implicit destructor;six reverse string destructions,unconditional no delete"),
    0x004A9540: (116, "library", "uninitialized_copy<LocalProfile>; stride176,allocator4A8960,EH cleanup"),
    0x004A95E0: (110, "library", "uninitialized_copy<LocalDemoBookmark>; stride112,allocator4A8910,EH cleanup"),
    0x004A96A0: (63, "library", "destroy<LocalDemoBookmark> range; stride112,four strings reverse order"),
    0x004A96E0: (109, "library", "uninitialized_fill_n<LocalDemoBookmark>; stride112,allocator4A8910,EH cleanup"),
    0x004A9780: (87, "library", "destroy<LocalProfile> range; stride176,six strings reverse order"),
    0x004A97E0: (112, "library", "uninitialized_fill_n<LocalProfile>; stride176,allocator4A8960,EH cleanup"),
    0x004A9880: (27, "library", "uninitialized_copy<LocalProfile> adapter ->4A9540"),
    0x004A98A0: (27, "library", "uninitialized_copy<LocalDemoBookmark> adapter ->4A95E0"),
    0x004A98C0: (23, "library", "destroy<LocalDemoBookmark> allocator adapter ->4A96A0"),
    0x004A98E0: (49, "library", "uninitialized_fill_n<LocalDemoBookmark> adapter ->4A96E0; destination+count*112"),
    0x004A9920: (23, "library", "destroy<LocalProfile> allocator adapter ->4A9780"),
    0x004A9940: (49, "library", "uninitialized_fill_n<LocalProfile> adapter ->4A97E0; destination+count*176"),
    0x004A9980: (795, "library", "vector<LocalDemoBookmark> fill insert; local four strings,max_size2492492,1.5x growth,reallocation and both tail cases"),
    0x004A9CF0: (754, "library", "vector<LocalProfile> fill insert; local six strings/two words,max_size1745D17,1.5x growth,both tail cases"),
    0x004AA040: (62, "library", "vector<LocalDemoBookmark> tidy; destroy4A96A0/free/zero pointer triple"),
    0x004AA090: (62, "library", "vector<LocalProfile> tidy; destroy4A9780/free/zero pointer triple"),
    0x004AA0E0: (115, "library", "vector<LocalDemoBookmark>::insert single ->4A9980; saved index,rebase iterator"),
    0x004AA160: (111, "library", "vector<LocalProfile>::insert single ->4A9CF0; saved index,rebase iterator"),
    0x004ABA60: (138, "library", "vector<LocalDemoBookmark>::push_back; stride112,spare construct4A96E0,else insert4AA0E0"),
    0x004ABAF0: (391, "library", "vector<LocalProfile>::operator=; stride176,self/empty,shorter,reallocate and construct-tail cases"),
    0x004ABC80: (134, "library", "vector<LocalProfile>::push_back; stride176,spare construct4A97E0,else insert4AA160"),
    0x004AC0D0: (40, "generated", "MenuEquipment; implicit default constructor; constructs four strings,leaves all six scalar members untouched"),
    0x004AC130: (112, "generated", "MenuEquipment; implicit copy assignment; four strings then six 32-bit scalar copies"),
    0x004AC1A0: (31, "library", "vector<MenuEquipment>::size; null begin0,else pointer difference/136"),
    0x004AC1C0: (31, "library", "vector<MenuEquipmentWithKits>::size; null begin0,else pointer difference/152"),
    0x004AC1E0: (112, "generated", "MenuEquipment; implicit copy constructor; four strings then six 32-bit scalar copies"),
    0x004AC2B0: (42, "library", "fill<MenuEquipment>; stride136,assignment4AC130"),
    0x004AC2E0: (59, "library", "copy<MenuEquipment>; forward stride136,assignment4AC130"),
    0x004AC320: (59, "library", "copy_backward<MenuEquipment>; reverse stride136,assignment4AC130"),
    0x004AC5E0: (23, "library", "allocator<MenuEquipment>::construct; null destination check,copy constructor4AC1E0"),
    0x004AC630: (87, "library", "vector<MenuEquipment> allocate; zero pointer triple,max_size1E1E1E1,allocate count*136"),
    0x004AC690: (138, "library", "map<string,vector<unsigned int>> sentinel allocation60; link words0,color+38=1,isnil+39=0 before header initialization"),
    0x004AC730: (47, "generated", "MenuEquipment; implicit destructor; four strings reverse order"),
    0x004AC760: (116, "library", "uninitialized_copy<MenuEquipment>; stride136,allocator4AC5E0,EH cleanup"),
    0x004AC800: (118, "library", "uninitialized-copy iterator adapter<MenuEquipment>; stride136,allocator4AC5E0,EH cleanup"),
    0x004AC930: (66, "library", "destroy<MenuEquipment> range; stride136,strings+54,+38,+1C,+0 reverse"),
    0x004AC980: (112, "library", "uninitialized_fill_n<MenuEquipment>; stride136,allocator4AC5E0,EH cleanup"),
    0x004ACC50: (85, "generated", "MenuEquipmentWithKits; implicit destructor; kitIndices vector free/zero then four base strings reverse"),
    0x004ACCB0: (27, "library", "uninitialized_copy<MenuEquipment> iterator/allocator adapter ->4AC760"),
    0x004ACCD0: (29, "library", "uninitialized_copy<MenuEquipment> iterator adapter ->4AC800"),
    0x004ACCF0: (77, "library", "copy_backward<MenuEquipmentWithKits>; reverse stride152,equipment assignment then vector<uint> assignment6A7D40"),
    0x004ACD40: (23, "library", "destroy<MenuEquipment> allocator adapter ->4AC930"),
    0x004ACD60: (45, "library", "uninitialized_fill_n<MenuEquipment> adapter ->4AC980,return destination+count*136"),
    0x004ACD90: (733, "library", "vector<MenuEquipment> fill insert; alias-safe record copy,max_size1E1E1E1,1.5x growth,reallocate and both in-place tail cases"),
    0x004AD0C0: (151, "library", "vector<MenuEquipment> copy constructor; size/136,allocate4AC630,copy4ACCD0"),
    0x004AD170: (60, "library", "fill<MenuEquipmentWithKits>; stride152,base assignment4AC130,vector<uint> assignment6A7D40"),
    0x004AD1B0: (62, "library", "vector<MenuEquipment> tidy; destroy4AC930/free/zero pointer triple"),
    0x004AD200: (66, "library", "vector<MenuEquipment>::erase; forward copy4AC2E0,destroy final,subtract136,return position"),
    0x004AD250: (109, "library", "vector<MenuEquipment>::insert one; save index,fill insert4ACD90,rebase returned iterator"),
    0x004AD2C0: (79, "generated", "MenuKit; implicit copy constructor; index,three strings,stamina float,equipment vector copy4AD0C0"),
    0x004AD310: (71, "library", "map<string,vector<uint>> node constructor; links,string key,vector copy,colour+38/isnil+39"),
    0x004AD360: (363, "library", "vector<MenuEquipment>::operator=; self/empty,shorter,reallocate and construct-tail cases"),
    0x004AD4D0: (47, "library", "allocator<MenuEquipmentWithKits>::construct; null guard,base copy4AC1E0,vector<uint> copy4781B0"),
    0x004AD500: (116, "library", "uninitialized_copy<MenuEquipmentWithKits>; stride152,allocator4AD4D0,EH cleanup"),
    0x004AD5A0: (94, "generated", "MenuKit; implicit destructor; equipment vector cleanup then three strings reverse"),
    0x004AD610: (134, "library", "vector<MenuEquipment>::push_back; spare construct4AC980(count1),else insert4AD250"),
    0x004AD6A0: (117, "library", "map<string,vector<uint>> node allocation60; node ctor4AD310,EH delete cleanup"),
    0x004AD730: (84, "library", "map<string,vector<uint>> subtree erase; isnil+39,recursive right/iterative left,vector free,key destroy,node free"),
    0x004AD7A0: (112, "library", "uninitialized_fill_n<MenuEquipmentWithKits>; stride152,allocator4AD4D0,EH cleanup"),
    0x004AD840: (107, "library", "copy_backward<MenuKit>; reverse stride108,index/three strings/float/equipment vector assignment"),
    0x004AD8B0: (105, "library", "destroy<MenuEquipmentWithKits> range; stride152,kitIndices vector free then base strings reverse"),
    0x004AD920: (23, "library", "allocator<MenuKit>::construct; null guard,copy4AD2C0"),
    0x004AD940: (106, "library", "copy<MenuKit>; forward stride108,index/three strings/float/equipment vector assignment"),
    0x004AE1F0: (380, "library", "map<string,vector<uint>> insert/rebalance; max_size5D1745C,node ctor4AD6A0,color/isnil38/39,red-black rotations"),
    0x004AE370: (97, "library", "fill<MenuKit>; stride108,index/three strings/float/equipment vector assignment"),
    0x004AE3E0: (27, "library", "uninitialized_copy<MenuEquipmentWithKits> adapter ->4AD500"),
    0x004AE400: (47, "library", "uninitialized_fill_n<MenuEquipmentWithKits> adapter ->4AD7A0,return destination+count*152"),
    0x004AE430: (205, "library", "map<string,vector<uint>> unique insert; lexicographic key descent,predecessor test,insert4AE1F0 or existing node"),
    0x004AE500: (176, "library", "map<string,vector<uint>> erase range; whole-tree reset fast path,else iterator increment/erase6FDAD0"),
    0x004AE5C0: (23, "library", "destroy<MenuEquipmentWithKits> allocator adapter ->4AD8B0"),
    0x004AE5E0: (110, "library", "uninitialized_copy<MenuKit>; stride108,allocator4AD920,EH cleanup"),
    0x004AE670: (109, "library", "uninitialized-copy iterator adapter<MenuKit>; stride108,allocator4AD920,EH cleanup"),
    0x004AE700: (415, "library", "map<string,vector<uint>> hinted insert; empty/begin/end/interior cases,fallback4AE430"),
    0x004AE8A0: (721, "library", "vector<MenuEquipmentWithKits> fill insert; alias-safe base/vector copy,max_size1AF286B,1.5x growth,reallocate and both tail cases"),
    0x004AEBD0: (109, "library", "uninitialized_fill_n<MenuKit>; stride108,allocator4AD920,EH cleanup"),
    0x004AEC60: (106, "library", "destroy<MenuKit> range; stride108,equipment vector tidy then hudName/templateName/file strings reverse"),
    0x004AECD0: (142, "library", "map<string,vector<uint>>::operator[]; lower_bound44D920,default vector and key,hinted insert4AE700,return mapped+28"),
    0x004AED70: (111, "library", "vector<MenuEquipmentWithKits>::insert one; save index,fill insert4AE8A0,rebase iterator"),
    0x004AEDE0: (27, "library", "uninitialized_copy<MenuKit> adapter ->4AE5E0"),
    0x004AEE00: (29, "library", "uninitialized_copy<MenuKit> iterator adapter ->4AE670"),
    0x004AEE20: (134, "library", "vector<MenuEquipmentWithKits>::push_back; spare construct4AD7A0(count1),else insert4AED70"),
    0x004AEEB0: (53, "library", "uninitialized_fill_n<MenuKit> adapter ->4AEBD0,return destination+count*108"),
    0x004AEEF0: (23, "library", "destroy<MenuKit> allocator adapter ->4AEC60"),
    0x004AEF10: (762, "library", "vector<MenuKit> fill insert; alias-safe record copy,max_size25ED097,1.5x growth,reallocate and both tail cases"),
    0x004AF5A0: (117, "library", "vector<MenuKit>::insert one; saved index,fill insert4AEF10,rebase iterator"),
    0x004AF620: (151, "library", "vector<MenuKit> copy constructor; size/108,allocate474110,copy4AEE00"),
    0x004AF6D0: (62, "library", "vector<MenuKit> tidy; destroy4AEC60/free/zero pointer triple"),
    0x004AF720: (131, "library", "vector<MenuKit>::push_back; spare construct4AEBD0(count1),else insert4AF5A0"),
    0x004AF7B0: (379, "library", "vector<MenuKit>::operator=; self/empty,shorter,reallocate and construct-tail cases"),
    0x004AF930: (85, "generated", "MenuTeam; implicit destructor; kit vector cleanup then path/name strings reverse"),
    0x004AFBE0: (94, "library", "copy_backward<MenuTeam>; reverse stride80,two words/two strings/kit vector assignment4AF7B0"),
    0x004AFC40: (69, "library", "allocator<MenuTeam>::construct; null guard,two words/two strings/kit vector copy4AF620"),
    0x004AFC90: (84, "library", "fill<MenuTeam>; stride80,two words/two strings/kit vector assignment4AF7B0"),
    0x004AFCF0: (110, "library", "uninitialized_copy<MenuTeam>; stride80,allocator4AFC40,EH cleanup"),
    0x004AFD80: (109, "library", "uninitialized_fill_n<MenuTeam>; stride80,allocator4AFC40,EH cleanup"),
    0x004AFE10: (97, "library", "destroy<MenuTeam> range; stride80,kit vector tidy then path/name strings reverse"),
    0x004AFE80: (27, "library", "uninitialized_copy<MenuTeam> adapter ->4AFCF0"),
    0x004AFEA0: (43, "library", "uninitialized_fill_n<MenuTeam> adapter ->4AFD80,return destination+count*80"),
    0x004AFED0: (23, "library", "destroy<MenuTeam> allocator adapter ->4AFE10"),
    0x004AFEF0: (722, "library", "vector<MenuTeam> fill insert; alias-safe record copy,max_size3333333,1.5x growth,reallocate and both tail cases"),
    0x004B0210: (105, "library", "vector<MenuTeam>::insert one; saved index,fill insert4AFEF0,rebase iterator"),
    0x004B0280: (131, "library", "vector<MenuTeam>::push_back; spare construct4AFD80(count1),else insert4B0210"),
    0x004B0AC0: (49, "generated", "GlobalSettings; scalar-deleting destructor with inlined string cleanup; vtable restore,two strings reverse,flags bit1 optional delete,return self"),
    0x004B0BEF: (3, "generated", "physicalMemoryMegabytes; catch continuation fragment inside4B0B80; EBP-14 return reload; raw4B0BE2..4B0BEA sets256 and handler continuation"),
    0x004B0BF2: (24, "generated", "physicalMemoryMegabytes; shared EH/ordinary epilogue fragment inside4B0B80; restore FS,pop callee-saved,RET; no independent function prologue"),
    0x004B1840: (122, "generated", "AudioSettings; defaulted destructor; compiler emits pending/current strings,quality enum then provider enum vectors; source Code/BF2/Game/AudioSettings.cpp has an out-of-line = default definition,not a handwritten cleanup body. Original vtable restored and cleanup order inspected."),
    0x004B2550: (76, "generated", "VideoSettings; scalar-deleting destructor with inlined four-string cleanup; table restore,flags bit1 optional delete,return self"),
    0x004B2F00: (37, "generated", "ControlSettings; scalar-deleting destructor with inlined mapped-name string cleanup; table restore,flags bit1 optional delete,return self"),
    0x004B34B0: (98, "library", "map<int,remap pointer>::find; signed lower_bound,exact-key test,end sentinel on absence"),
    0x004B38C0: (157, "generated", "GameServerSettings; defaulted destructor; compiler emits thirteen strings in reverse member order; source Code/BF2/Game/GameServerSettings.cpp has an out-of-line = default definition,not a handwritten cleanup body. Original vtable restored and cleanup order inspected."),
    0x004B52A0: (79, "library", "copy<GeneralServerEntry>; forward stride64,two string assignments,two integer copies"),
    0x004B52F0: (79, "library", "copy_backward<GeneralServerEntry>; reverse stride64,two string assignments,two integers"),
    0x004B5340: (143, "library", "swap<GeneralServerEntry>; copy temporary,two memberwise assignments,reverse string destruction"),
    0x004B5410: (65, "library", "set<string>::lower_bound; lexicographic descent,color/isnil+29"),
    0x004B5460: (65, "library", "fill<GeneralServerEntry>; stride64,two strings/two ints"),
    0x004B54B0: (55, "library", "allocator<GeneralServerEntry>::construct; null guard,two strings/two ints"),
    0x004B54F0: (181, "library", "push_heap<GeneralServerEntry,PlayedLess>; parent comparison at+3C,shift rows,install value,destroy by-value strings"),
    0x004B55B0: (333, "library", "rotate<GeneralServerEntry>; GCD cycles,stride64,memberwise movement,temporary string cleanup"),
    0x004B5700: (110, "library", "uninitialized_copy<GeneralServerEntry>; stride64,allocator4B54B0,EH cleanup"),
    0x004B57A0: (370, "library", "sort median guess<GeneralServerEntry,PlayedLess>; median3 or ninther when distance>40,swap4B5340"),
    0x004B5920: (256, "library", "adjust_heap<GeneralServerEntry,PlayedLess>; choose larger child at+3C,shift rows,push_heap4B54F0"),
    0x004B5A30: (131, "library", "pop_heap<GeneralServerEntry,PlayedLess>; move first to result,adjust_heap4B5920,by-value strings cleanup"),
    0x004B6510: (85, "library", "set<string>::find; lower_bound4B5410,reverse comparison,return end if missing"),
    0x004B6570: (109, "library", "uninitialized_fill_n<GeneralServerEntry>; stride64,allocator4B54B0,EH cleanup"),
    0x004B6610: (378, "library", "sort partition<GeneralServerEntry,PlayedLess>; pivot4B57A0,equal range expansion,two cursors,swap4B5340"),
    0x004B6790: (116, "library", "make_heap<GeneralServerEntry,PlayedLess>; reverse parent loop,temporary row,adjust_heap4B5920"),
    0x004B6B80: (27, "library", "uninitialized_copy<GeneralServerEntry> adapter ->4B5700"),
    0x004B6BA0: (102, "library", "insertion_sort<GeneralServerEntry,PlayedLess>; signed count comparison+3C,rotate4B55B0"),
    0x004B6C10: (46, "library", "destroy<GeneralServerEntry> range; stride64,strings+1C then+0"),
    0x004B6C40: (42, "library", "uninitialized_fill_n<GeneralServerEntry> adapter ->4B6570,return destination+count*64"),
    0x004B6C70: (585, "library", "vector<GeneralServerEntry> fill insert; alias-safe copy,max_size3FFFFFF,1.5x growth,reallocate and both tail cases"),
    0x004B6F10: (129, "library", "sort_heap<GeneralServerEntry,PlayedLess>; decrement end64,pop_heap4B5A30 until size1"),
    0x004B6FA0: (80, "library", "vector<GeneralServerEntry>::erase; forward copy4B52A0,destroy last two strings,subtract64,return position"),
    0x004B6FF0: (54, "library", "vector<GeneralServerEntry> tidy; destroy4B6C10/free/zero pointer triple"),
    0x004B7030: (213, "library", "sort<GeneralServerEntry,PlayedLess> introsort; threshold32,partition4B6610,depth*=3/4,smaller-side recursion,heap fallback4B6790/4B6F10,insertion4B6BA0"),
    0x004B7110: (146, "generated", "GeneralSettings; defaulted destructor; compiler emits history/favourites/played-help vectors,then BFTV/filter/sort strings; source Code/BF2/Game/GeneralSettings.cpp has an out-of-line = default definition,not a handwritten cleanup body. Original vtable restored and cleanup order inspected."),
    0x004B7A20: (100, "library", "vector<GeneralServerEntry>::push_back; spare construct4B6570(count1),else insert4B6C70"),
    0x004B9AA0: (81, "library", "transform<string::iterator,string::iterator,int(*)(int)>; input/output iterators,empty range returns output; MOVSX signed char,indirect unary call,AL byte store,advance both,return final iterator. Caller4C1970 supplies C tolower from import87F58C."),
    0x004B9B00: (110, "library", "uninitialized_copy<string-int row>; source and destination advance32,allocator construction5948B0,EH scope for partial output; used by HapticSettings weapon map and ICF-shared string-int vectors."),
    0x004B9BA0: (109, "library", "uninitialized_fill_n<string-int row>; count loop,unsigned count<=0 exit,destination stride32,allocator construction5948B0,EH scope; HapticSettings push_back spare path."),
    0x004BD160: (27, "library", "uninitialized_copy<string-int row> iterator adapter ->4B9B00; forwards input begin/end,output and allocator; RET12."),
    0x004C1B30: (49, "generated", "DemoLibraryEntry; implicit destructor; reverse strings at+74,+58,+3C,+20,+4,final destructor tail jump; version int needs no cleanup. Source record implicitly generates it."),
    0x004C1C10: (31, "library", "vector<DemoLibraryEntry>::size; begin+4 null gives0,else(end+8-begin)/144 with reciprocal38E38E39 and signed correction; no engine state."),
    0x004C1C30: (87, "generated", "DemoLibraryEntry; implicit copy constructor; copy int+0,then five string copy constructors+4,+20,+3C,+58,+74; source record implicitly generates it."),
    0x004C1C90: (120, "library", "copy<DemoLibraryEntry>; empty guard; forward stride144,version int and five string assignments in declaration order; returns output iterator."),
    0x004C1D10: (124, "library", "copy_backward<DemoLibraryEntry>; empty guard; decrement source/destination144 before version/five string assignments; returns output begin."),
    0x004C1E30: (108, "library", "fill<DemoLibraryEntry>; empty guard; repeat source row assignment into range,stride144,version then five string assignments."),
    0x004C1EA0: (23, "library", "allocator<DemoLibraryEntry>::construct; null destination no-op; otherwise copy constructor4C1C30; RET8."),
    0x004C1F10: (57, "library", "allocator<DemoLibraryEntry>::destroy; five string destructors reverse at+74,+58,+3C,+20,+4; no scalar effect;RET4."),
    0x004C1F50: (116, "library", "uninitialized_copy<DemoLibraryEntry>; empty guard,source/output stride144,allocator4C1EA0,MSVC EH scope with partial-output cleanup; returns output end."),
    0x004C2020: (76, "library", "destroy<DemoLibraryEntry> range; empty guard; for each stride144,destroy strings reverse+74,+58,+3C,+20,+4; RET8."),
    0x004C2070: (112, "library", "uninitialized_fill_n<DemoLibraryEntry>; count0 guard,stride144,allocator4C1EA0,MSVC EH partial-output cleanup."),
    0x004C2110: (27, "library", "uninitialized_copy<DemoLibraryEntry> iterator adapter ->4C1F50; forwards begin/end/output/allocator; RET12."),
    0x004C2130: (23, "library", "destroy<DemoLibraryEntry> allocator adapter ->4C2020; forwards begin/end; RET8."),
    0x004C2150: (43, "library", "uninitialized_fill_n<DemoLibraryEntry> iterator adapter ->4C2070; returns destination+count*144; RET12."),
    0x004C2180: (719, "library", "vector<DemoLibraryEntry> fill insert; alias-safe row copy4C1C30 even for count0,max_size1C71C71,length failure44D780,capacity1.5x or required. Reallocate: prefix copy,fill,tail copy,old destroy/free,publish triple; spare capacity: tail shorter than insertion and tail>=insertion cases use uninitialized copies/fills,copy_backward4C1D10,fill4C1E30. EH cleanup and reverse five-string temporary destruction. Complete raw instructions read beyond false-noreturn delete metadata."),
    0x004C24A0: (105, "library", "vector<DemoLibraryEntry>::insert single; save index or0 for empty vector,call fill-insert4C2180 with count1,rebase resulting iterator to possibly new begin; RET12."),
    0x004C29A0: (134, "library", "vector<DemoLibraryEntry>::push_back; begin nonnull,size<capacity constructs1 at end via4C2070 and advances144;otherwise insert4C24A0."),
    0x004C3500: (80, "library", "vector<string>::pop_back; empty guard;destroy last28-byte string then decrement end28."),
    0x004C4250: (34, "library", "map tree destructor/tidy; erase subtree4C4190 rooted at sentinel->parent,free sentinel. Full raw tail inspected."),
    0x004C87D0: (105, "library", "list<StoredPacket-like12-byte value> node allocation; new12,write next/prev and one word payload;EH cleanup. Exact element source type not established."),
    0x004CC740: (55, "generated", "DemoAvailableInfo; implicit destructor; Two strings at0/+1C,buffer triple+40/+44/+48;conditional vector storage free,zero pointers,then strings reverse+1C/0. Source DemoAvailableInfo has no explicit destructor;member order generates this cleanup. Complete raw58-byte body confirms tail past falsely noreturn delete."),
    0x004D3E70: (117, "library", "ordered-tree node allocation; new24 and node constructor80D490 forwarding five inputs,EH cleanup."),
    0x004D4430: (380, "library", "ordered-tree insertion/rebalance; length limit1FFFFFFD,24-byte node,red/black fields+14/+15,root/extreme linking and left/right rotations."),
    0x004D4D20: (181, "library", "ordered-tree unique insert; signed int key at+0C,lower_bound walk,isnil+15,predecessor duplicate check,insert4D4430,iterator+Boolean result."),
    0x004EA750: (78, "library", "ordered-tree left rotation; links+0/+4/+8,isnil+15,root/parent child relink."),
    0x004EA7A0: (82, "library", "ordered-tree right rotation; links+0/+4/+8,isnil+15,root/parent child relink."),
    0x004EA840: (77, "library", "vector<8-byte value> allocate;zero pointer triple,count0 false,max_size1FFFFFFF,length error5368E0,allocate count*8,set begin/end/capacity."),
    0x004EA890: (117, "library", "ordered-tree node allocation;new24,constructor6CF2D0 with five inputs,EH cleanup."),
    0x004EAD40: (44, "library", "fill_n<8-byte value>;count loop,stride8,two dword copies,return end."),
    0x004EAD70: (447, "library", "map<int,float> insertion/rebalance;max1FFFFFFD,allocate node4EA890,key/payload,red/black field+14/+15,rotations and root recolor."),
    0x004EB160: (604, "library", "map<int,float>::erase(iterator);reject nil iterator,successor,splice one/two-child node,update extrema,red/black fixup,delete node,decrement size. Complete raw tail and mirrored fixups inspected."),
    0x004EB4C0: (185, "library", "map<int,float> unique insert;signed key lower_bound/predecessor check,insert4EAD70 or duplicate iterator,false."),
    0x004EE370: (117, "library", "ordered-tree node allocation;new24,constructor80D490 forwards5 inputs;EH cleanup."),
    0x004EFA00: (380, "library", "ordered-tree insertion/rebalance;max1FFFFFFD,allocate4EE370,link and rotate black/red nodes+14/+15,return inserted iterator."),
    0x004F75F0: (73, "library", "vector<T> length-error throw;construct vector<T> too long string,length_error and _CxxThrowException;no engine object behavior."),
    0x004F7640: (58, "library", "copy_backward<string-int row>;empty guard,reverse stride32,string assignment then scalar+1C,return output begin."),
    0x004F7790: (44, "library", "fill<string-int row>;forward stride32,string assignment then scalar+1C from constant source."),
    0x004F77C0: (33, "library", "copy_backward<4-byte value>;memmove from input range into destination ending at output;return destination start."),
    0x004F77F0: (34, "library", "allocator<string-int row>::construct;null destination guard,string copy ctor,copy scalar+1C."),
    0x004F7A00: (77, "library", "vector<4-byte value> allocate;zero triple,count0 false,limit3FFFFFFF,length error4F75F0,allocate4*count,empty end/capacity."),
    0x004F7A50: (43, "library", "copy<4-byte value>;memmove count*4 then return destination+bytecount."),
    0x004F8240: (29, "library", "uninitialized_copy<string-int row> allocator adapter;forward to4F7A80."),
    0x004F8260: (27, "library", "uninitialized-copy iterator adapter<string-int row>;forward to4F7B00."),
    0x004F8510: (42, "library", "uninitialized_fill_n<string-int row> adapter;call4F7DD0,return dest+count*32."),
    0x004F8540: (36, "library", "destroy<string-int row> range;stride32,string destructor per row;scalar untouched."),
    0x00507D7E: (49, "library", "ordered-tree node constructor;next,parent,right then copy12-byte value at+C,+10,+14,color byte+18 from arg,nil+19false."),
    0x00507DAF: (54, "library", "ordered-tree iterator increment;right subtree minimum or parent climb,nil flag+19."),
    0x00507DE5: (38, "library", "pair<int,int>::operator<;signed first-key comparison,then signed second iff first equal;returnsBoolean."),
    0x00507E0B: (69, "library", "ordered-tree left rotation;nil+19,child/parent/root updates."),
    0x00507E50: (71, "library", "ordered-tree right rotation;nil+19,child/parent/root updates."),
    0x00507E97: (63, "library", "ordered-tree iterator decrement;end uses rightmost,left-subtree maximum or parent climb;nil+19."),
    0x00507ED6: (31, "library", "allocator/string deleting wrapper;destroy string,flag&1 conditionally frees memory,return original pointer. Library operation,not engine teardown."),
    0x00509D39: (88, "library", "ordered-tree node allocate;new28,constructor507D7E copying12-byte key/value,EH cleanup."),
    0x00509DA4: (117, "library", "ordered-tree sentinel allocate;new28,zero next/parent/right,color+18black1,nil+19false before container publishes niltrue."),
    0x00509E61: (332, "library", "ordered-tree insertion/rebalance;max15555553,28-byte nodes,color+18,nil+19,left/right mirrored rotations and root black."),
    0x00509FAD: (37, "library", "ordered-tree constructor;allocate sentinel509DA4,set nil+19,self links,count0."),
    0x00509FD2: (588, "library", "ordered-tree erase;reject nil,successor,splice/link/extreme updates,mirrored color fixups,color+18,nil+19,free node and count--. Complete raw tail inspected."),
    0x0050A23C: (38, "library", "ordered-tree clear;erase subtree509E2C then sentinel self links,count0."),
    0x0050A262: (161, "library", "ordered-tree unique insert;pair comparator507DE5,lower_bound/predecessor/duplicate,insert509E61 and iterator+bool result."),
    0x0050A303: (83, "library", "ordered-tree erase range;whole-range fast clear50A23C,otherwise increment/erase until last,return iterator."),
    0x0050A356: (29, "library", "destroy<string-int row> range;stride32,call507ED6 with deleting flag0 (string destructor only)."),
    0x0050A373: (27, "library", "list<ConsoleObject*>::push_back instantiation for TU-static list9AFBDC;forwards this/value to410FFF."),
    0x0050B357: (113, "generated", "objectTemplate.animationSystem1P; console macro constructor; original vtables 0x008ADB78"),
    0x0050B3C8: (70, "generated", "objectTemplate.animationSystem1P; console macro executeObjectMethod; original vtables 0x008ADB78"),
    0x0050B40E: (117, "generated", "objectTemplate.animationSystem1P; console macro setArgFromString; original vtables 0x008ADB78"),
    0x0050B483: (113, "generated", "objectTemplate.animationSystem3P; console macro constructor; original vtables 0x008ADC10"),
    0x0050B4F4: (70, "generated", "objectTemplate.animationSystem3P; console macro executeObjectMethod; original vtables 0x008ADC10"),
    0x0050B53A: (117, "generated", "objectTemplate.animationSystem3P; console macro setArgFromString; original vtables 0x008ADC10"),
    0x0050BEF1: (113, "generated", "objectTemplate.sprintRecoverTime; console macro constructor; original vtables 0x008AE048"),
    0x0050BF62: (77, "generated", "objectTemplate.sprintRecoverTime; console macro setArgFromString; original vtables 0x008AE048"),
    0x0050BFAF: (95, "generated", "objectTemplate.sprintRecoverTime; console macro executeObjectMethod; original vtables 0x008AE048"),
    0x0050C00E: (113, "generated", "objectTemplate.sprintDissipationTime; console macro constructor; original vtables 0x008AE0E0"),
    0x0050C07F: (77, "generated", "objectTemplate.sprintDissipationTime; console macro setArgFromString; original vtables 0x008AE0E0"),
    0x0050C0CC: (95, "generated", "objectTemplate.sprintDissipationTime; console macro executeObjectMethod; original vtables 0x008AE0E0"),
    0x0050C12B: (113, "generated", "objectTemplate.sprintLimit; console macro constructor; original vtables 0x008AE180"),
    0x0050C19C: (77, "generated", "objectTemplate.sprintLimit; console macro setArgFromString; original vtables 0x008AE180"),
    0x0050C1E9: (95, "generated", "objectTemplate.sprintLimit; console macro executeObjectMethod; original vtables 0x008AE180"),
    0x0050C248: (35, "generated", "objectTemplate.seek.directionBonus;objectTemplate.sprintLimit; console macro getObjectRange; original vtables 0x008AE180,0x008B9758"),
    0x0050C633: (18, "generated", "objectTemplate.animationSystem1P;objectTemplate.animationSystem3P;objectTemplate.skeleton; console macro isObjectActive; original vtables 0x008AE3D8,0x008AE468,0x008AE4F0"),
    0x0050C700: (113, "generated", "objectTemplate.animationSystem1P; console macro constructor; original vtables 0x008AE468"),
    0x0050C771: (70, "generated", "objectTemplate.animationSystem1P; console macro executeObjectMethod; original vtables 0x008AE468"),
    0x0050C7B7: (117, "generated", "objectTemplate.animationSystem1P; console macro setArgFromString; original vtables 0x008AE468"),
    0x0050C82C: (113, "generated", "objectTemplate.animationSystem3P; console macro constructor; original vtables 0x008AE4F0"),
    0x0050C89D: (70, "generated", "objectTemplate.animationSystem3P; console macro executeObjectMethod; original vtables 0x008AE4F0"),
    0x0050C8E3: (117, "generated", "objectTemplate.animationSystem3P; console macro setArgFromString; original vtables 0x008AE4F0"),
    0x0050D2F1: (113, "generated", "objectTemplate.team; console macro constructor; original vtables 0x008AEA38"),
    0x0050D362: (77, "generated", "objectTemplate.team; console macro setArgFromString; original vtables 0x008AEA38"),
    0x005105A4: (113, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro constructor; original vtables 0x008B0418"),
    0x00510615: (77, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro setArgFromString; original vtables 0x008B0418"),
    0x0051172B: (113, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro constructor; original vtables 0x008B0D70"),
    0x0051179C: (77, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro setArgFromString; original vtables 0x008B0D70"),
    0x005117E9: (101, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro executeObjectMethod; original vtables 0x008B0D70"),
    0x00511F25: (113, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro constructor; original vtables 0x008B1120"),
    0x00511F96: (77, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro setArgFromString; original vtables 0x008B1120"),
    0x00511FE3: (101, "generated", "objectTemplate.fire.showWeaponAfterReloadDelay; console macro executeObjectMethod; original vtables 0x008B1120"),
    0x0051A2BD: (141, "generated", "objectTemplate.timeToLive; console macro constructor; original vtables 0x008B5268"),
    0x0051A34A: (121, "generated", "objectTemplate.timeToLive; console macro executeObjectMethod; original vtables 0x008B5268"),
    0x0051A3C3: (131, "generated", "objectTemplate.timeToLive; console macro setArgFromString; original vtables 0x008B5268"),
    0x0051BACA: (113, "generated", "objectTemplate.startDelay; console macro constructor; original vtables 0x008B5EF0"),
    0x0051BB3B: (77, "generated", "objectTemplate.startDelay; console macro setArgFromString; original vtables 0x008B5EF0"),
    0x0051BBE7: (113, "generated", "objectTemplate.visibleOn3dMap; console macro constructor; original vtables 0x008B5F78"),
    0x0051BC58: (77, "generated", "objectTemplate.visibleOn3dMap; console macro setArgFromString; original vtables 0x008B5F78"),
    0x0051BCFB: (113, "generated", "objectTemplate.3dMapIcon; console macro constructor; original vtables 0x008B6010"),
    0x0051BD6C: (77, "generated", "objectTemplate.3dMapIcon; console macro setArgFromString; original vtables 0x008B6010"),
    0x0051BE0F: (113, "generated", "objectTemplate.acceleration; console macro constructor; original vtables 0x008B60A0"),
    0x0051BE80: (77, "generated", "objectTemplate.acceleration; console macro setArgFromString; original vtables 0x008B60A0"),
    0x0051BECD: (95, "generated", "objectTemplate.acceleration; console macro executeObjectMethod; original vtables 0x008B60A0"),
    0x0051BF2C: (113, "generated", "objectTemplate.maxSpeed; console macro constructor; original vtables 0x008B6138"),
    0x0051BF9D: (77, "generated", "objectTemplate.maxSpeed; console macro setArgFromString; original vtables 0x008B6138"),
    0x0051BFEA: (95, "generated", "objectTemplate.maxSpeed; console macro executeObjectMethod; original vtables 0x008B6138"),
    0x0051C3DE: (113, "generated", "objectTemplate.collision.hasCollisionEffect; console macro constructor; original vtables 0x008B6388"),
    0x0051C44F: (77, "generated", "objectTemplate.collision.hasCollisionEffect; console macro setArgFromString; original vtables 0x008B6388"),
    0x0051C49C: (92, "generated", "objectTemplate.collision.hasCollisionEffect; console macro executeObjectMethod; original vtables 0x008B6388"),
    0x0051C4F8: (113, "generated", "objectTemplate.collision.bouncing; console macro constructor; original vtables 0x008B6430"),
    0x0051C581: (77, "generated", "objectTemplate.collision.bouncing; console macro setArgFromString; original vtables 0x008B6430"),
    0x0051C5CE: (92, "generated", "objectTemplate.collision.bouncing; console macro executeObjectMethod; original vtables 0x008B6430"),
    0x0051C62A: (113, "generated", "objectTemplate.collision.hasCollisionEffect; console macro constructor; original vtables 0x008B64C8"),
    0x0051C69B: (77, "generated", "objectTemplate.collision.hasCollisionEffect; console macro setArgFromString; original vtables 0x008B64C8"),
    0x0051C6E8: (92, "generated", "objectTemplate.collision.hasCollisionEffect; console macro executeObjectMethod; original vtables 0x008B64C8"),
    0x0051C744: (113, "generated", "objectTemplate.collision.bouncing; console macro constructor; original vtables 0x008B6550"),
    0x0051C7B5: (77, "generated", "objectTemplate.collision.bouncing; console macro setArgFromString; original vtables 0x008B6550"),
    0x0051C802: (92, "generated", "objectTemplate.collision.bouncing; console macro executeObjectMethod; original vtables 0x008B6550"),
    0x0051CAB3: (113, "generated", "objectTemplate.collision.hasCollisionEffect; console macro constructor; original vtables 0x008B6720"),
    0x0051CB24: (77, "generated", "objectTemplate.collision.hasCollisionEffect; console macro setArgFromString; original vtables 0x008B6720"),
    0x0051CB71: (92, "generated", "objectTemplate.collision.hasCollisionEffect; console macro executeObjectMethod; original vtables 0x008B6720"),
    0x0051CBCD: (113, "generated", "objectTemplate.collision.bouncing; console macro constructor; original vtables 0x008B67A8"),
    0x0051CC3E: (77, "generated", "objectTemplate.collision.bouncing; console macro setArgFromString; original vtables 0x008B67A8"),
    0x0051CC8B: (92, "generated", "objectTemplate.collision.bouncing; console macro executeObjectMethod; original vtables 0x008B67A8"),
    0x0051CF45: (113, "generated", "objectTemplate.collision.hasCollisionEffect; console macro constructor; original vtables 0x008B6968"),
    0x0051CFB6: (77, "generated", "objectTemplate.collision.hasCollisionEffect; console macro setArgFromString; original vtables 0x008B6968"),
    0x0051D003: (92, "generated", "objectTemplate.collision.hasCollisionEffect; console macro executeObjectMethod; original vtables 0x008B6968"),
    0x0051D05F: (113, "generated", "objectTemplate.collision.bouncing; console macro constructor; original vtables 0x008B69F0"),
    0x0051D0D0: (77, "generated", "objectTemplate.collision.bouncing; console macro setArgFromString; original vtables 0x008B69F0"),
    0x0051D11D: (92, "generated", "objectTemplate.collision.bouncing; console macro executeObjectMethod; original vtables 0x008B69F0"),
    0x00521D40: (113, "generated", "objectTemplate.seek.trackingDelay; console macro constructor; original vtables 0x008B9588"),
    0x00521DB1: (77, "generated", "objectTemplate.seek.trackingDelay; console macro setArgFromString; original vtables 0x008B9588"),
    0x00521DFE: (98, "generated", "objectTemplate.seek.trackingDelay; console macro executeObjectMethod; original vtables 0x008B9588"),
    0x00521F80: (113, "generated", "objectTemplate.seek.targetType; console macro constructor; original vtables 0x008B96C0"),
    0x00522009: (50, "generated", "objectTemplate.controlsCategory;objectTemplate.detonation.triggerType;objectTemplate.seek.targetType;objectTemplate.targetType; console macro checkObjectRange; original vtables 0x008B7CC8,0x008B96C0,0x008B9878,0x008BFBB0,0x008C2E70"),
    0x00522097: (77, "generated", "objectTemplate.seek.targetType; console macro setArgFromString; original vtables 0x008B96C0"),
    0x00522155: (68, "generated", "objectTemplate.seek.directionBonus;objectTemplate.sprintLimit; console macro checkObjectRange; original vtables 0x008AE180,0x008B9758"),
    0x0052224B: (204, "generated", "objectTemplate.seek.directionBonus;objectTemplate.sprintLimit; console macro getObjectRangeAsString; original vtables 0x008AE180,0x008B9758"),
    0x00522317: (113, "generated", "objectTemplate.seek.trackingDelay; console macro constructor; original vtables 0x008B97F0"),
    0x00522388: (77, "generated", "objectTemplate.seek.trackingDelay; console macro setArgFromString; original vtables 0x008B97F0"),
    0x00522437: (113, "generated", "objectTemplate.seek.targetType; console macro constructor; original vtables 0x008B9878"),
    0x005224C0: (92, "generated", "objectTemplate.seek.targetType; console macro executeObjectMethod; original vtables 0x008B9878"),
    0x0052251C: (77, "generated", "objectTemplate.seek.targetType; console macro setArgFromString; original vtables 0x008B9878"),
    0x00522B30: (113, "generated", "objectTemplate.respawnDelay; console macro constructor; original vtables 0x008B9BF8"),
    0x00522BA1: (77, "generated", "objectTemplate.respawnDelay; console macro setArgFromString; original vtables 0x008B9BF8"),
    0x005232D7: (113, "generated", "objectTemplate.respawnDelay; console macro constructor; original vtables 0x008B9F70"),
    0x00523348: (77, "generated", "objectTemplate.respawnDelay; console macro setArgFromString; original vtables 0x008B9F70"),
    0x00523DFB: (113, "generated", "objectTemplate.timeToLive; console macro constructor; original vtables 0x008BA4B8"),
    0x00523E6C: (77, "generated", "objectTemplate.timeToLive; console macro setArgFromString; original vtables 0x008BA4B8"),
    0x00523EB9: (109, "generated", "objectTemplate.timeToLive; console macro executeObjectMethod; original vtables 0x008BA4B8"),
    0x00524051: (113, "generated", "objectTemplate.team; console macro constructor; original vtables 0x008BA5D0"),
    0x005240C2: (77, "generated", "objectTemplate.team; console macro setArgFromString; original vtables 0x008BA5D0"),
    0x00524F69: (113, "generated", "objectTemplate.controlPointId; console macro constructor; original vtables 0x008BACD0"),
    0x00524FEC: (77, "generated", "objectTemplate.controlPointId; console macro setArgFromString; original vtables 0x008BACD0"),
    0x00526906: (113, "generated", "objectTemplate.radius; console macro constructor; original vtables 0x008BB8D8"),
    0x00526977: (77, "generated", "objectTemplate.radius; console macro setArgFromString; original vtables 0x008BB8D8"),
    0x005269C4: (95, "generated", "objectTemplate.radius; console macro executeObjectMethod; original vtables 0x008BB8D8"),
    0x00526A23: (113, "generated", "objectTemplate.team; console macro constructor; original vtables 0x008BB968"),
    0x00526A94: (77, "generated", "objectTemplate.team; console macro setArgFromString; original vtables 0x008BB968"),
    0x00526AE1: (86, "generated", "objectTemplate.team; console macro executeObjectMethod; original vtables 0x008BB968"),
    0x00526D3C: (208, "generated", "objectTemplate.addVehicleType; console macro constructor; original vtables 0x008BBA80"),
    0x00526E0C: (106, "generated", "objectTemplate.addVehicleType; console macro executeObjectMethod; original vtables 0x008BBA80"),
    0x00526E76: (285, "generated", "objectTemplate.addVehicleType; console macro setArgFromString; original vtables 0x008BBA80"),
    0x0052713A: (113, "generated", "objectTemplate.workOnVehicles; console macro constructor; original vtables 0x008BBBA8"),
    0x005271AB: (77, "generated", "objectTemplate.workOnVehicles; console macro setArgFromString; original vtables 0x008BBBA8"),
    0x005271F8: (86, "generated", "objectTemplate.workOnVehicles; console macro executeObjectMethod; original vtables 0x008BBBA8"),
    0x0052724E: (113, "generated", "objectTemplate.workOnSoldiers; console macro constructor; original vtables 0x008BBC40"),
    0x005272BF: (18, "generated", "objectTemplate.addAmmoType;objectTemplate.addVehicleType;objectTemplate.radius;objectTemplate.setHealth;objectTemplate.team;objectTemplate.workOnSoldiers;objectTemplate.workOnVehicles; console macro isObjectActive; original vtables 0x008BB8D8,0x008BB968,0x008BB9F0,0x008BBA80,0x008BBB18,0x008BBBA8,0x008BBC40"),
    0x005272D1: (77, "generated", "objectTemplate.workOnSoldiers; console macro setArgFromString; original vtables 0x008BBC40"),
    0x0052731E: (86, "generated", "objectTemplate.workOnSoldiers; console macro executeObjectMethod; original vtables 0x008BBC40"),
    0x00527374: (113, "generated", "objectTemplate.radius; console macro constructor; original vtables 0x008BBCD8"),
    0x005273E5: (77, "generated", "objectTemplate.radius; console macro setArgFromString; original vtables 0x008BBCD8"),
    0x00527432: (95, "generated", "objectTemplate.radius; console macro executeObjectMethod; original vtables 0x008BBCD8"),
    0x00527491: (113, "generated", "objectTemplate.team; console macro constructor; original vtables 0x008BBD60"),
    0x00527502: (77, "generated", "objectTemplate.team; console macro setArgFromString; original vtables 0x008BBD60"),
    0x0052754F: (86, "generated", "objectTemplate.team; console macro executeObjectMethod; original vtables 0x008BBD60"),
    0x005275A5: (113, "generated", "objectTemplate.workOnVehicles; console macro constructor; original vtables 0x008BBDE8"),
    0x00527616: (77, "generated", "objectTemplate.workOnVehicles; console macro setArgFromString; original vtables 0x008BBDE8"),
    0x00527663: (86, "generated", "objectTemplate.workOnVehicles; console macro executeObjectMethod; original vtables 0x008BBDE8"),
    0x005276B9: (113, "generated", "objectTemplate.workOnSoldiers; console macro constructor; original vtables 0x008BBE70"),
    0x0052772A: (77, "generated", "objectTemplate.workOnSoldiers; console macro setArgFromString; original vtables 0x008BBE70"),
    0x00527777: (86, "generated", "objectTemplate.workOnSoldiers; console macro executeObjectMethod; original vtables 0x008BBE70"),
    0x005281C0: (113, "generated", "objectTemplate.visibleOn3dMap; console macro constructor; original vtables 0x008BC448"),
    0x00528231: (77, "generated", "objectTemplate.visibleOn3dMap; console macro setArgFromString; original vtables 0x008BC448"),
    0x0052827E: (86, "generated", "objectTemplate.visibleOn3dMap; console macro executeObjectMethod; original vtables 0x008BC448"),
    0x005282D4: (113, "generated", "objectTemplate.3dMapIcon; console macro constructor; original vtables 0x008BC4D0"),
    0x00528345: (77, "generated", "objectTemplate.3dMapIcon; console macro setArgFromString; original vtables 0x008BC4D0"),
    0x00528392: (86, "generated", "objectTemplate.3dMapIcon; console macro executeObjectMethod; original vtables 0x008BC4D0"),
    0x005283E8: (113, "generated", "objectTemplate.addVehicleType; console macro constructor; original vtables 0x008BC568"),
    0x0052846B: (77, "generated", "objectTemplate.addVehicleType; console macro setArgFromString; original vtables 0x008BC568"),
    0x0052A7F8: (113, "generated", "objectTemplate.cockpitLod; console macro constructor; original vtables 0x008BD4C0"),
    0x0052A869: (77, "generated", "objectTemplate.cockpitLod; console macro setArgFromString; original vtables 0x008BD4C0"),
    0x0052A8B6: (86, "generated", "objectTemplate.cockpitLod; console macro executeObjectMethod; original vtables 0x008BD4C0"),
    0x0052A90C: (113, "generated", "objectTemplate.cockpitSubGeom; console macro constructor; original vtables 0x008BD550"),
    0x0052A97D: (77, "generated", "objectTemplate.cockpitSubGeom; console macro setArgFromString; original vtables 0x008BD550"),
    0x0052A9CA: (86, "generated", "objectTemplate.cockpitSubGeom; console macro executeObjectMethod; original vtables 0x008BD550"),
    0x0052ACB5: (128, "generated", "objectTemplate.regulateYaw; console macro constructor; original vtables 0x008BD708"),
    0x0052AD35: (107, "generated", "objectTemplate.regulateYaw; console macro setArgFromString; original vtables 0x008BD708"),
    0x0052ADA0: (114, "generated", "objectTemplate.regulateYaw; console macro executeObjectMethod; original vtables 0x008BD708"),
    0x0052AE2C: (128, "generated", "objectTemplate.regulatePitch; console macro constructor; original vtables 0x008BD798"),
    0x0052AEAC: (107, "generated", "objectTemplate.regulatePitch; console macro setArgFromString; original vtables 0x008BD798"),
    0x0052AF17: (114, "generated", "objectTemplate.regulatePitch; console macro executeObjectMethod; original vtables 0x008BD798"),
    0x0052AFA3: (128, "generated", "objectTemplate.regulateRoll; console macro constructor; original vtables 0x008BD830"),
    0x0052B023: (107, "generated", "objectTemplate.regulateRoll; console macro setArgFromString; original vtables 0x008BD830"),
    0x0052B08E: (114, "generated", "objectTemplate.regulateRoll; console macro executeObjectMethod; original vtables 0x008BD830"),
    0x0052BBA8: (113, "generated", "objectTemplate.sprintRecoverTime; console macro constructor; original vtables 0x008BDE28"),
    0x0052BC19: (77, "generated", "objectTemplate.sprintRecoverTime; console macro setArgFromString; original vtables 0x008BDE28"),
    0x0052BC66: (117, "generated", "objectTemplate.sprintRecoverTime; console macro executeObjectMethod; original vtables 0x008BDE28"),
    0x0052BCDB: (113, "generated", "objectTemplate.sprintDissipationTime; console macro constructor; original vtables 0x008BDEB0"),
    0x0052BD4C: (77, "generated", "objectTemplate.sprintDissipationTime; console macro setArgFromString; original vtables 0x008BDEB0"),
    0x0052BD99: (117, "generated", "objectTemplate.sprintDissipationTime; console macro executeObjectMethod; original vtables 0x008BDEB0"),
    0x0052BE0E: (113, "generated", "objectTemplate.sprintLimit; console macro constructor; original vtables 0x008BDF38"),
    0x0052BE7F: (77, "generated", "objectTemplate.sprintLimit; console macro setArgFromString; original vtables 0x008BDF38"),
    0x0052F540: (88, "generated", "objectTemplate.seek.targetType;objectTemplate.targetType; console macro getReturnValueAsString; original vtables 0x008B96C0,0x008B9878,0x008BFBB0"),
    0x0052F5E5: (113, "generated", "objectTemplate.timeToLive; console macro constructor; original vtables 0x008BFC40"),
    0x0052F656: (77, "generated", "objectTemplate.timeToLive; console macro setArgFromString; original vtables 0x008BFC40"),
    0x0052F6A3: (89, "generated", "objectTemplate.timeToLive; console macro executeObjectMethod; original vtables 0x008BFC40"),
    0x00530645: (113, "generated", "objectTemplate.radius; console macro constructor; original vtables 0x008C0438"),
    0x005306B6: (77, "generated", "objectTemplate.radius; console macro setArgFromString; original vtables 0x008C0438"),
    0x00530762: (113, "generated", "objectTemplate.triggerId; console macro constructor; original vtables 0x008C04C0"),
    0x005307D3: (77, "generated", "objectTemplate.triggerId; console macro setArgFromString; original vtables 0x008C04C0"),
    0x00530F2F: (113, "generated", "objectTemplate.radius; console macro constructor; original vtables 0x008C08F0"),
    0x00530FA0: (77, "generated", "objectTemplate.radius; console macro setArgFromString; original vtables 0x008C08F0"),
    0x00530FED: (95, "generated", "objectTemplate.radius; console macro executeObjectMethod; original vtables 0x008C08F0"),
    0x0053104C: (113, "generated", "objectTemplate.triggerId; console macro constructor; original vtables 0x008C0978"),
    0x005310BD: (77, "generated", "objectTemplate.triggerId; console macro setArgFromString; original vtables 0x008C0978"),
    0x0053110A: (86, "generated", "objectTemplate.triggerId; console macro executeObjectMethod; original vtables 0x008C0978"),
    0x00531160: (113, "generated", "objectTemplate.events; console macro constructor; original vtables 0x008C0A00"),
    0x005311D1: (77, "generated", "objectTemplate.events; console macro setArgFromString; original vtables 0x008C0A00"),
    0x0053121E: (86, "generated", "objectTemplate.events; console macro executeObjectMethod; original vtables 0x008C0A00"),
    0x00531274: (113, "generated", "objectTemplate.chance; console macro constructor; original vtables 0x008C0A90"),
    0x005312E5: (77, "generated", "objectTemplate.chance; console macro setArgFromString; original vtables 0x008C0A90"),
    0x00531332: (89, "generated", "objectTemplate.chance; console macro executeObjectMethod; original vtables 0x008C0A90"),
    0x0053138B: (113, "generated", "objectTemplate.averageTimeBetweenTests; console macro constructor; original vtables 0x008C0B20"),
    0x005313FC: (77, "generated", "objectTemplate.averageTimeBetweenTests; console macro setArgFromString; original vtables 0x008C0B20"),
    0x00531449: (95, "generated", "objectTemplate.averageTimeBetweenTests; console macro executeObjectMethod; original vtables 0x008C0B20"),
    0x005314A8: (113, "generated", "objectTemplate.minimumTimeBetweenTriggering; console macro constructor; original vtables 0x008C0BC0"),
    0x00531519: (77, "generated", "objectTemplate.minimumTimeBetweenTriggering; console macro setArgFromString; original vtables 0x008C0BC0"),
    0x00531566: (95, "generated", "objectTemplate.minimumTimeBetweenTriggering; console macro executeObjectMethod; original vtables 0x008C0BC0"),
    0x005315C5: (113, "generated", "objectTemplate.triggerForEachActivatingPlayer; console macro constructor; original vtables 0x008C0C68"),
    0x00531636: (18, "generated", "objectTemplate.averageTimeBetweenTests;objectTemplate.chance;objectTemplate.events;objectTemplate.minimumTimeBetweenTriggering;objectTemplate.radius;objectTemplate.triggerForEachActivatingPlayer;objectTemplate.triggerId; console macro isObjectActive; original vtables 0x008C08F0,0x008C0978,0x008C0A00,0x008C0A90,0x008C0B20,0x008C0BC0,0x008C0C68"),
    0x00531648: (77, "generated", "objectTemplate.triggerForEachActivatingPlayer; console macro setArgFromString; original vtables 0x008C0C68"),
    0x00531695: (86, "generated", "objectTemplate.triggerForEachActivatingPlayer; console macro executeObjectMethod; original vtables 0x008C0C68"),
    0x005316EB: (113, "generated", "objectTemplate.radius; console macro constructor; original vtables 0x008C0D10"),
    0x0053175C: (77, "generated", "objectTemplate.radius; console macro setArgFromString; original vtables 0x008C0D10"),
    0x005317A9: (95, "generated", "objectTemplate.radius; console macro executeObjectMethod; original vtables 0x008C0D10"),
    0x00531808: (113, "generated", "objectTemplate.triggerId; console macro constructor; original vtables 0x008C0D98"),
    0x00531879: (77, "generated", "objectTemplate.triggerId; console macro setArgFromString; original vtables 0x008C0D98"),
    0x005318C6: (86, "generated", "objectTemplate.triggerId; console macro executeObjectMethod; original vtables 0x008C0D98"),
    0x0053191C: (113, "generated", "objectTemplate.events; console macro constructor; original vtables 0x008C0E20"),
    0x0053198D: (77, "generated", "objectTemplate.events; console macro setArgFromString; original vtables 0x008C0E20"),
    0x005319DA: (86, "generated", "objectTemplate.events; console macro executeObjectMethod; original vtables 0x008C0E20"),
    0x00531A30: (113, "generated", "objectTemplate.chance; console macro constructor; original vtables 0x008C0EA8"),
    0x00531AA1: (77, "generated", "objectTemplate.chance; console macro setArgFromString; original vtables 0x008C0EA8"),
    0x00531AEE: (89, "generated", "objectTemplate.chance; console macro executeObjectMethod; original vtables 0x008C0EA8"),
    0x00531B47: (113, "generated", "objectTemplate.averageTimeBetweenTests; console macro constructor; original vtables 0x008C0F30"),
    0x00531BB8: (77, "generated", "objectTemplate.averageTimeBetweenTests; console macro setArgFromString; original vtables 0x008C0F30"),
    0x00531C05: (95, "generated", "objectTemplate.averageTimeBetweenTests; console macro executeObjectMethod; original vtables 0x008C0F30"),
    0x00531C64: (113, "generated", "objectTemplate.minimumTimeBetweenTriggering; console macro constructor; original vtables 0x008C0FB8"),
    0x00531CD5: (77, "generated", "objectTemplate.minimumTimeBetweenTriggering; console macro setArgFromString; original vtables 0x008C0FB8"),
    0x00531D22: (95, "generated", "objectTemplate.minimumTimeBetweenTriggering; console macro executeObjectMethod; original vtables 0x008C0FB8"),
    0x00531D81: (113, "generated", "objectTemplate.triggerForEachActivatingPlayer; console macro constructor; original vtables 0x008C1040"),
    0x00531DF2: (77, "generated", "objectTemplate.triggerForEachActivatingPlayer; console macro setArgFromString; original vtables 0x008C1040"),
    0x00531E3F: (86, "generated", "objectTemplate.triggerForEachActivatingPlayer; console macro executeObjectMethod; original vtables 0x008C1040"),
    0x0053254B: (113, "generated", "objectTemplate.type; console macro constructor; original vtables 0x008C1450"),
    0x005325BC: (77, "generated", "objectTemplate.type; console macro setArgFromString; original vtables 0x008C1450"),
    0x00532ADC: (113, "generated", "objectTemplate.radius; console macro constructor; original vtables 0x008C1730"),
    0x00532B4D: (77, "generated", "objectTemplate.radius; console macro setArgFromString; original vtables 0x008C1730"),
    0x00532B9A: (109, "generated", "objectTemplate.radius; console macro executeObjectMethod; original vtables 0x008C1730"),
    0x00532C07: (113, "generated", "objectTemplate.team; console macro constructor; original vtables 0x008C17B8"),
    0x00532C78: (77, "generated", "objectTemplate.team; console macro setArgFromString; original vtables 0x008C17B8"),
    0x00533E80: (113, "generated", "objectTemplate.controlPointId; console macro constructor; original vtables 0x008C2150"),
    0x00533EF1: (77, "generated", "objectTemplate.controlPointId; console macro setArgFromString; original vtables 0x008C2150"),
    0x00535CC2: (36, "generated", "objectTemplate.controlsCategory;objectTemplate.detonation.triggerType;objectTemplate.seek.targetType;objectTemplate.targetType; console macro getObjectRange; original vtables 0x008B7CC8,0x008B96C0,0x008B9878,0x008BFBB0,0x008C2E70"),
    0x00535CE6: (195, "generated", "objectTemplate.controlsCategory;objectTemplate.detonation.triggerType;objectTemplate.seek.targetType;objectTemplate.targetType; console macro getObjectRangeAsString; original vtables 0x008B7CC8,0x008B96C0,0x008B9878,0x008BFBB0,0x008C2E70"),
    0x00536446: (33, "library", "ordered-tree destructor/tidy;erase full [sentinel->left,sentinel) range via50A303,free sentinel,zero head+4/count+8. Complete raw45-byte tail after falsely noreturn delete read;50A303 full-range arm calls50A23C;node key comparator507DE5 is lexicographic two signed ints. Element source name not established."),
    0x00536473: (22, "library", "destroy<32-byte string-bearing row> allocator adapter;load first and last from arguments,forward to50A356,which strides32 and calls string deleting wrapper507ED6 with flag0."),
    0x00536523: (591, "library", "vector<4-byte value> fill insert;alias-safe local copy,limit3FFFFFFF,1.5x capacity growth with overflow guard;allocation/copy/fill/destruction/deallocation and both in-place tail cases. Full branch set and587-byte discontiguous export plus raw listing inspected. Scalar/pointer element name is unobservable here."),
    0x00536785: (76, "library", "uninitialized_copy<4-byte value> allocator adapter;forward first/end loop,stride4,null destination skips scalar construction;EH frame and cleanup;returns destination end."),
    0x005367DB: (49, "library", "vector<32-byte string-bearing row>::tidy;nonnull begin destroys range with50A356 (stride32 string destructor),frees storage;then zero begin/end/capacity. Full50-byte raw body including tail after falsely noreturn delete inspected."),
    0x00536844: (74, "library", "uninitialized_fill_n<4-byte value>;count loop,stride4,null destination guard,copy same source word;EH cleanup frame;no engine behavior."),
    0x00536898: (72, "library", "vector<4-byte value>::insert one;save prior position index (zero for empty),call536523 withcount1,rebase returned iterator after possible reallocation and write caller result storage."),
    0x005368E0: (46, "library", "vector length-error helper;construct \"vector<T> too long\" string,length_error via402DD0,then CxxThrowException83D44E with typeinfo9508EC;no engine return value."),
    0x00550833: (125, "generated", "objectTemplate.geometry; console macro constructor; original vtables 0x008C8600"),
    0x005508B0: (122, "generated", "objectTemplate.geometry; console macro executeObjectMethod; original vtables 0x008C8600"),
    0x0055092A: (117, "generated", "objectTemplate.geometry; console macro setArgFromString; original vtables 0x008C8600"),
    0x0055099F: (113, "generated", "objectTemplate.geometryPart; console macro constructor; original vtables 0x008C8690"),
    0x00550A10: (77, "generated", "objectTemplate.geometryPart; console macro setArgFromString; original vtables 0x008C8690"),
    0x00550A5D: (88, "generated", "objectTemplate.geometryPart; console macro executeObjectMethod; original vtables 0x008C8690"),
    0x00550AB5: (113, "generated", "objectTemplate.collisionPart; console macro constructor; original vtables 0x008C8728"),
    0x00550B26: (77, "generated", "objectTemplate.collisionPart; console macro setArgFromString; original vtables 0x008C8728"),
    0x00550B73: (88, "generated", "objectTemplate.collisionPart; console macro executeObjectMethod; original vtables 0x008C8728"),
    0x005510DD: (175, "generated", "objectTemplate.mapMaterial; console macro constructor; original vtables 0x008C8A28"),
    0x0055118C: (87, "generated", "objectTemplate.mapMaterial; console macro executeObjectMethod; original vtables 0x008C8A28"),
    0x005511E3: (207, "generated", "objectTemplate.mapMaterial; console macro setArgFromString; original vtables 0x008C8A28"),
    0x00551957: (113, "generated", "objectTemplate.hasMobilePhysics; console macro constructor; original vtables 0x008C8DB8"),
    0x005519C8: (77, "generated", "objectTemplate.hasMobilePhysics; console macro setArgFromString; original vtables 0x008C8DB8"),
    0x00551A15: (99, "generated", "objectTemplate.hasMobilePhysics; console macro executeObjectMethod; original vtables 0x008C8DB8"),
    0x00551A78: (113, "generated", "objectTemplate.hasCollisionPhysics; console macro constructor; original vtables 0x008C8E50"),
    0x00551AE9: (77, "generated", "objectTemplate.hasCollisionPhysics; console macro setArgFromString; original vtables 0x008C8E50"),
    0x00551B9B: (113, "generated", "objectTemplate.hasPointPhysics; console macro constructor; original vtables 0x008C8EE8"),
    0x00551C0C: (77, "generated", "objectTemplate.hasPointPhysics; console macro setArgFromString; original vtables 0x008C8EE8"),
    0x00551C59: (57, "generated", "objectTemplate.hasPointPhysics; console macro executeObjectMethod; original vtables 0x008C8EE8"),
    0x00551C92: (113, "generated", "objectTemplate.hasRotationalPointPhysics; console macro constructor; original vtables 0x008C8F80"),
    0x00551D03: (77, "generated", "objectTemplate.hasRotationalPointPhysics; console macro setArgFromString; original vtables 0x008C8F80"),
    0x00551D89: (113, "generated", "objectTemplate.collisionGroups; console macro constructor; original vtables 0x008C9020"),
    0x00551DFA: (77, "generated", "objectTemplate.collisionGroups; console macro setArgFromString; original vtables 0x008C9020"),
    0x00551E9D: (113, "generated", "objectTemplate.hasResponsePhysics; console macro constructor; original vtables 0x008C90B8"),
    0x00551F0E: (77, "generated", "objectTemplate.hasResponsePhysics; console macro setArgFromString; original vtables 0x008C90B8"),
    0x005520A9: (113, "generated", "objectTemplate.physicsType; console macro constructor; original vtables 0x008C91F8"),
    0x0055211A: (88, "generated", "objectTemplate.physicsType; console macro getReturnValueAsString; original vtables 0x008C91F8,0x008D2290"),
    0x00552172: (48, "generated", "objectTemplate.physicsType; console macro checkObjectRange; original vtables 0x008C91F8,0x008D2290"),
    0x005521A2: (77, "generated", "objectTemplate.physicsType; console macro setArgFromString; original vtables 0x008C91F8"),
    0x00552362: (113, "generated", "objectTemplate.drag; console macro constructor; original vtables 0x008C9320"),
    0x005523D3: (77, "generated", "objectTemplate.drag; console macro setArgFromString; original vtables 0x008C9320"),
    0x00552420: (89, "generated", "objectTemplate.drag; console macro executeObjectMethod; original vtables 0x008C9320"),
    0x00552479: (133, "generated", "objectTemplate.dragOffset; console macro constructor; original vtables 0x008C93B0"),
    0x005524FE: (115, "generated", "objectTemplate.dragOffset; console macro setArgFromString; original vtables 0x008C93B0"),
    0x00552571: (122, "generated", "objectTemplate.dragOffset; console macro executeObjectMethod; original vtables 0x008C93B0"),
    0x00552603: (133, "generated", "objectTemplate.dragModifier; console macro constructor; original vtables 0x008C9440"),
    0x00552688: (115, "generated", "objectTemplate.dragModifier; console macro setArgFromString; original vtables 0x008C9440"),
    0x005526FB: (130, "generated", "objectTemplate.dragModifier; console macro executeObjectMethod; original vtables 0x008C9440"),
    0x0055279E: (113, "generated", "objectTemplate.mass; console macro constructor; original vtables 0x008C94D8"),
    0x0055280F: (77, "generated", "objectTemplate.mass; console macro setArgFromString; original vtables 0x008C94D8"),
    0x0055285C: (95, "generated", "objectTemplate.mass; console macro executeObjectMethod; original vtables 0x008C94D8"),
    0x005528BB: (133, "generated", "objectTemplate.centerOfMassOffset; console macro constructor; original vtables 0x008C9568"),
    0x00552940: (115, "generated", "objectTemplate.centerOfMassOffset; console macro setArgFromString; original vtables 0x008C9568"),
    0x005529B3: (130, "generated", "objectTemplate.centerOfMassOffset; console macro executeObjectMethod; original vtables 0x008C9568"),
    0x00552A56: (133, "generated", "objectTemplate.centerOfCollisionOffset; console macro constructor; original vtables 0x008C9600"),
    0x00552ADB: (115, "generated", "objectTemplate.centerOfCollisionOffset; console macro setArgFromString; original vtables 0x008C9600"),
    0x00552B4E: (130, "generated", "objectTemplate.centerOfCollisionOffset; console macro executeObjectMethod; original vtables 0x008C9600"),
    0x00552BF1: (133, "generated", "objectTemplate.inertiaModifier; console macro constructor; original vtables 0x008C96A0"),
    0x00552C76: (115, "generated", "objectTemplate.inertiaModifier; console macro setArgFromString; original vtables 0x008C96A0"),
    0x00552CE9: (130, "generated", "objectTemplate.inertiaModifier; console macro executeObjectMethod; original vtables 0x008C96A0"),
    0x00552D8C: (113, "generated", "objectTemplate.gravityModifier; console macro constructor; original vtables 0x008C9738"),
    0x00552DFD: (77, "generated", "objectTemplate.gravityModifier; console macro setArgFromString; original vtables 0x008C9738"),
    0x00552E4A: (95, "generated", "objectTemplate.gravityModifier; console macro executeObjectMethod; original vtables 0x008C9738"),
    0x00552EA9: (113, "generated", "objectTemplate.isSleeping; console macro constructor; original vtables 0x008C97D0"),
    0x00552F1A: (77, "generated", "objectTemplate.isSleeping; console macro setArgFromString; original vtables 0x008C97D0"),
    0x00552F67: (97, "generated", "objectTemplate.isSleeping; console macro executeObjectMethod; original vtables 0x008C97D0"),
    0x00552FC8: (113, "generated", "objectTemplate.floaterMod; console macro constructor; original vtables 0x008C9860"),
    0x00553039: (77, "generated", "objectTemplate.floaterMod; console macro setArgFromString; original vtables 0x008C9860"),
    0x00553086: (95, "generated", "objectTemplate.floaterMod; console macro executeObjectMethod; original vtables 0x008C9860"),
    0x005530E5: (113, "generated", "objectTemplate.otherCollisionLod; console macro constructor; original vtables 0x008C98F0"),
    0x00553156: (77, "generated", "objectTemplate.otherCollisionLod; console macro setArgFromString; original vtables 0x008C98F0"),
    0x005531A3: (86, "generated", "objectTemplate.otherCollisionLod; console macro executeObjectMethod; original vtables 0x008C98F0"),
    0x005556B6: (113, "generated", "objectTemplate.respawnDelay; console macro constructor; original vtables 0x008CABC0"),
    0x00555739: (77, "generated", "objectTemplate.respawnDelay; console macro setArgFromString; original vtables 0x008CABC0"),
    0x00555C95: (133, "generated", "objectTemplate.maxSpeed; console macro constructor; original vtables 0x008CAE00"),
    0x00555D1A: (115, "generated", "objectTemplate.maxSpeed; console macro setArgFromString; original vtables 0x008CAE00"),
    0x00555D8D: (130, "generated", "objectTemplate.maxSpeed; console macro executeObjectMethod; original vtables 0x008CAE00"),
    0x00555FCB: (133, "generated", "objectTemplate.acceleration; console macro constructor; original vtables 0x008CAF20"),
    0x00556050: (115, "generated", "objectTemplate.acceleration; console macro setArgFromString; original vtables 0x008CAF20"),
    0x005560C3: (130, "generated", "objectTemplate.acceleration; console macro executeObjectMethod; original vtables 0x008CAF20"),
    0x0055725B: (128, "generated", "objectTemplate.regulateYaw; console macro constructor; original vtables 0x008CB808"),
    0x005572DB: (107, "generated", "objectTemplate.regulateYaw; console macro setArgFromString; original vtables 0x008CB808"),
    0x00557346: (114, "generated", "objectTemplate.regulateYaw; console macro executeObjectMethod; original vtables 0x008CB808"),
    0x005573CF: (128, "generated", "objectTemplate.regulatePitch; console macro constructor; original vtables 0x008CB890"),
    0x0055744F: (107, "generated", "objectTemplate.regulatePitch; console macro setArgFromString; original vtables 0x008CB890"),
    0x005574BA: (114, "generated", "objectTemplate.regulatePitch; console macro executeObjectMethod; original vtables 0x008CB890"),
    0x00557543: (128, "generated", "objectTemplate.regulateRoll; console macro constructor; original vtables 0x008CB918"),
    0x005575C3: (107, "generated", "objectTemplate.regulateRoll; console macro setArgFromString; original vtables 0x008CB918"),
    0x0055762E: (114, "generated", "objectTemplate.regulateRoll; console macro executeObjectMethod; original vtables 0x008CB918"),
    0x0055A94A: (113, "generated", "objectTemplate.cockpitLod; console macro constructor; original vtables 0x008CD2F8"),
    0x0055A9BB: (77, "generated", "objectTemplate.cockpitLod; console macro setArgFromString; original vtables 0x008CD2F8"),
    0x0055AA08: (86, "generated", "objectTemplate.cockpitLod; console macro executeObjectMethod; original vtables 0x008CD2F8"),
    0x0055AA5E: (113, "generated", "objectTemplate.cockpitSubGeom; console macro constructor; original vtables 0x008CD380"),
    0x0055AAE1: (77, "generated", "objectTemplate.cockpitSubGeom; console macro setArgFromString; original vtables 0x008CD380"),
    0x0055AB2E: (86, "generated", "objectTemplate.cockpitSubGeom; console macro executeObjectMethod; original vtables 0x008CD380"),
    0x0055BBC3: (125, "generated", "objectTemplate.geometry; console macro constructor; original vtables 0x008CDBF8"),
    0x0055BC40: (123, "generated", "objectTemplate.geometry; console macro executeObjectMethod; original vtables 0x008CDBF8"),
    0x0055BCBB: (117, "generated", "objectTemplate.geometry; console macro setArgFromString; original vtables 0x008CDBF8"),
    0x0055C207: (113, "generated", "objectTemplate.castsDynamicShadow; console macro constructor; original vtables 0x008CDED0"),
    0x0055C278: (77, "generated", "objectTemplate.castsDynamicShadow; console macro setArgFromString; original vtables 0x008CDED0"),
    0x0055C2C5: (103, "generated", "objectTemplate.castsDynamicShadow; console macro executeObjectMethod; original vtables 0x008CDED0"),
    0x0055CD93: (133, "generated", "objectTemplate.color; console macro constructor; original vtables 0x008CE4B8"),
    0x0055CE18: (115, "generated", "objectTemplate.color; console macro setArgFromString; original vtables 0x008CE4B8"),
    0x0055CE8B: (132, "generated", "objectTemplate.color; console macro executeObjectMethod; original vtables 0x008CE4B8"),
    0x0055DF09: (113, "generated", "objectTemplate.intensity; console macro constructor; original vtables 0x008CECC8"),
    0x0055DF7A: (77, "generated", "objectTemplate.intensity; console macro setArgFromString; original vtables 0x008CECC8"),
    0x0055DFC7: (107, "generated", "objectTemplate.intensity; console macro executeObjectMethod; original vtables 0x008CECC8"),
    0x005604C2: (133, "generated", "objectTemplate.color; console macro constructor; original vtables 0x008CFDA0"),
    0x00560547: (115, "generated", "objectTemplate.color; console macro setArgFromString; original vtables 0x008CFDA0"),
    0x005605BA: (113, "generated", "objectTemplate.color; console macro executeObjectMethod; original vtables 0x008CFDA0"),
    0x0056062B: (113, "generated", "objectTemplate.randomSize; console macro constructor; original vtables 0x008CFE28"),
    0x0056069C: (77, "generated", "objectTemplate.randomSize; console macro setArgFromString; original vtables 0x008CFE28"),
    0x005606E9: (87, "generated", "objectTemplate.randomSize; console macro executeObjectMethod; original vtables 0x008CFE28"),
    0x00560740: (113, "generated", "objectTemplate.size; console macro constructor; original vtables 0x008CFEB8"),
    0x005607B1: (77, "generated", "objectTemplate.size; console macro setArgFromString; original vtables 0x008CFEB8"),
    0x005607FE: (87, "generated", "objectTemplate.size; console macro executeObjectMethod; original vtables 0x008CFEB8"),
    0x00560855: (113, "generated", "objectTemplate.randomRotation; console macro constructor; original vtables 0x008CFF48"),
    0x005608C6: (77, "generated", "objectTemplate.randomRotation; console macro setArgFromString; original vtables 0x008CFF48"),
    0x00560913: (87, "generated", "objectTemplate.randomRotation; console macro executeObjectMethod; original vtables 0x008CFF48"),
    0x00560A7F: (113, "generated", "objectTemplate.animationEnable; console macro constructor; original vtables 0x008D0070"),
    0x00560AF0: (77, "generated", "objectTemplate.animationEnable; console macro setArgFromString; original vtables 0x008D0070"),
    0x00560B3D: (95, "generated", "objectTemplate.animationEnable; console macro executeObjectMethod; original vtables 0x008D0070"),
    0x00560B9C: (113, "generated", "objectTemplate.animationSpeed; console macro constructor; original vtables 0x008D0108"),
    0x00560C0D: (77, "generated", "objectTemplate.animationSpeed; console macro setArgFromString; original vtables 0x008D0108"),
    0x00560C5A: (87, "generated", "objectTemplate.animationSpeed; console macro executeObjectMethod; original vtables 0x008D0108"),
    0x00560ED5: (113, "generated", "objectTemplate.setAnimationFrameWidthRelative; console macro constructor; original vtables 0x008D02D8"),
    0x00560F46: (77, "generated", "objectTemplate.setAnimationFrameWidthRelative; console macro setArgFromString; original vtables 0x008D02D8"),
    0x00560F93: (43, "generated", "objectTemplate.setAnimationFrameWidthRelative; console macro executeObjectMethod; original vtables 0x008D02D8"),
    0x00560FBE: (113, "generated", "objectTemplate.setAnimationFrameHeightRelative; console macro constructor; original vtables 0x008D0380"),
    0x0056102F: (77, "generated", "objectTemplate.setAnimationFrameHeightRelative; console macro setArgFromString; original vtables 0x008D0380"),
    0x0056107C: (43, "generated", "objectTemplate.setAnimationFrameHeightRelative; console macro executeObjectMethod; original vtables 0x008D0380"),
    0x005610A7: (113, "generated", "objectTemplate.animationRandomizedStartFrame; console macro constructor; original vtables 0x008D0428"),
    0x00561118: (77, "generated", "objectTemplate.animationRandomizedStartFrame; console macro setArgFromString; original vtables 0x008D0428"),
    0x00561165: (95, "generated", "objectTemplate.animationRandomizedStartFrame; console macro executeObjectMethod; original vtables 0x008D0428"),
    0x005611C4: (113, "generated", "objectTemplate.animationFrameCount; console macro constructor; original vtables 0x008D04D0"),
    0x00561235: (77, "generated", "objectTemplate.animationFrameCount; console macro setArgFromString; original vtables 0x008D04D0"),
    0x00561282: (84, "generated", "objectTemplate.animationFrameCount; console macro executeObjectMethod; original vtables 0x008D04D0"),
    0x005612D6: (113, "generated", "objectTemplate.animationFrameCountX; console macro constructor; original vtables 0x008D0568"),
    0x00561347: (77, "generated", "objectTemplate.animationFrameCountX; console macro setArgFromString; original vtables 0x008D0568"),
    0x00561394: (84, "generated", "objectTemplate.animationFrameCountX; console macro executeObjectMethod; original vtables 0x008D0568"),
    0x00561610: (113, "generated", "objectTemplate.startAtCreation; console macro constructor; original vtables 0x008D0738"),
    0x00561681: (77, "generated", "objectTemplate.startAtCreation; console macro setArgFromString; original vtables 0x008D0738"),
    0x005616CE: (86, "generated", "objectTemplate.startAtCreation; console macro executeObjectMethod; original vtables 0x008D0738"),
    0x00561B89: (113, "generated", "objectTemplate.lodDistance; console macro constructor; original vtables 0x008D0A30"),
    0x00561BFA: (77, "generated", "objectTemplate.lodDistance; console macro setArgFromString; original vtables 0x008D0A30"),
    0x00561C47: (95, "generated", "objectTemplate.lodDistance; console macro executeObjectMethod; original vtables 0x008D0A30"),
    0x005621A2: (141, "generated", "objectTemplate.timeToLive; console macro constructor; original vtables 0x008D0C00"),
    0x0056222F: (116, "generated", "objectTemplate.timeToLive; console macro executeObjectMethod; original vtables 0x008D0C00"),
    0x005622A3: (131, "generated", "objectTemplate.timeToLive; console macro setArgFromString; original vtables 0x008D0C00"),
    0x00562326: (141, "generated", "objectTemplate.intensity; console macro constructor; original vtables 0x008D0C88"),
    0x005623B3: (116, "generated", "objectTemplate.intensity; console macro executeObjectMethod; original vtables 0x008D0C88"),
    0x00562427: (131, "generated", "objectTemplate.intensity; console macro setArgFromString; original vtables 0x008D0C88"),
    0x00562B47: (88, "generated", "objectTemplate.Transparency;objectTemplate.delay;objectTemplate.drag;objectTemplate.emitRangeX;objectTemplate.emitRangeY;objectTemplate.emitRangeZ;objectTemplate.fire.fireStartDelay;objectTemplate.gravityModifier;objectTemplate.intensity;objectTemplate.positionalSpeedInDof;objectTemplate.positionalSpeedInRight;objectTemplate.positionalSpeedInUp;objectTemplate.randomAgeFactor;objectTemplate.recoil.recoilForceLeftRight;objectTemplate.recoil.recoilForceUp;objectTemplate.relativePositionInDof;objectTemplate.relativePositionInRight;objectTemplate.relativePositionInUp;objectTemplate.rotationalSpeedInDof;objectTemplate.rotationalSpeedInRight;objectTemplate.rotationalSpeedInUp;objectTemplate.size;objectTemplate.startRotation;objectTemplate.timeToLive;objectTemplate.zRotation; console macro getReturnValueAsString; original vtables 0x008AFAA8,0x008B3A20,0x008B3AC0,0x008B5268,0x008D0B70,0x008D0C00,0x008D0C88,0x008D0D10,0x008D0DB0,0x008D0E50,0x008D0EF0,0x008D0F90,0x008D1028,0x008D10C8,0x008D1168,0x008D1200,0x008D12A0,0x008D1338,0x008D2438,0x008D24C0,0x008D2548,0x008D25D0,0x008D2A98,0x008D3AF0,0x008D3B80,0x008D3C10,0x008D79A8,0x008D7A30"),
    0x00563905: (113, "generated", "objectTemplate.showInFirstPerson; console macro constructor; original vtables 0x008D1588"),
    0x00563976: (77, "generated", "objectTemplate.showInFirstPerson; console macro setArgFromString; original vtables 0x008D1588"),
    0x005639C3: (86, "generated", "objectTemplate.showInFirstPerson; console macro executeObjectMethod; original vtables 0x008D1588"),
    0x00563A19: (113, "generated", "objectTemplate.showInThirdPerson; console macro constructor; original vtables 0x008D1620"),
    0x00563A8A: (77, "generated", "objectTemplate.showInThirdPerson; console macro setArgFromString; original vtables 0x008D1620"),
    0x00563AD7: (86, "generated", "objectTemplate.showInThirdPerson; console macro executeObjectMethod; original vtables 0x008D1620"),
    0x0056484A: (125, "generated", "objectTemplate.geometry; console macro constructor; original vtables 0x008D1C90"),
    0x005648C7: (122, "generated", "objectTemplate.geometry; console macro executeObjectMethod; original vtables 0x008D1C90"),
    0x00564941: (117, "generated", "objectTemplate.geometry; console macro setArgFromString; original vtables 0x008D1C90"),
    0x005649B6: (113, "generated", "objectTemplate.geometryPart; console macro constructor; original vtables 0x008D1D18"),
    0x00564A27: (77, "generated", "objectTemplate.geometryPart; console macro setArgFromString; original vtables 0x008D1D18"),
    0x00564D53: (113, "generated", "objectTemplate.collisionPart; console macro constructor; original vtables 0x008D1EC8"),
    0x00564DC4: (77, "generated", "objectTemplate.collisionPart; console macro setArgFromString; original vtables 0x008D1EC8"),
    0x00564FD9: (113, "generated", "objectTemplate.hasMobilePhysics; console macro constructor; original vtables 0x008D1FE8"),
    0x0056504A: (77, "generated", "objectTemplate.hasMobilePhysics; console macro setArgFromString; original vtables 0x008D1FE8"),
    0x00565097: (86, "generated", "objectTemplate.hasMobilePhysics; console macro executeObjectMethod; original vtables 0x008D1FE8"),
    0x005650ED: (113, "generated", "objectTemplate.hasCollisionPhysics; console macro constructor; original vtables 0x008D2070"),
    0x0056515E: (77, "generated", "objectTemplate.hasCollisionPhysics; console macro setArgFromString; original vtables 0x008D2070"),
    0x005651AB: (86, "generated", "objectTemplate.hasCollisionPhysics; console macro executeObjectMethod; original vtables 0x008D2070"),
    0x00565201: (113, "generated", "objectTemplate.hasResponsePhysics; console macro constructor; original vtables 0x008D20F8"),
    0x00565272: (77, "generated", "objectTemplate.hasResponsePhysics; console macro setArgFromString; original vtables 0x008D20F8"),
    0x005652EE: (113, "generated", "objectTemplate.hasPointPhysics; console macro constructor; original vtables 0x008D2180"),
    0x0056535F: (77, "generated", "objectTemplate.hasPointPhysics; console macro setArgFromString; original vtables 0x008D2180"),
    0x005653DB: (113, "generated", "objectTemplate.hasRotationalPointPhysics; console macro constructor; original vtables 0x008D2208"),
    0x0056544C: (77, "generated", "objectTemplate.hasRotationalPointPhysics; console macro setArgFromString; original vtables 0x008D2208"),
    0x005654C8: (113, "generated", "objectTemplate.physicsType; console macro constructor; original vtables 0x008D2290"),
    0x00565539: (77, "generated", "objectTemplate.physicsType; console macro setArgFromString; original vtables 0x008D2290"),
    0x005655E5: (33, "generated", "objectTemplate.physicsType; console macro getObjectRange; original vtables 0x008C91F8,0x008D2290"),
    0x00565606: (188, "generated", "objectTemplate.physicsType; console macro getObjectRangeAsString; original vtables 0x008C91F8,0x008D2290"),
    0x005657A8: (113, "generated", "objectTemplate.collisionGroups; console macro constructor; original vtables 0x008D23B0"),
    0x00565819: (77, "generated", "objectTemplate.collisionGroups; console macro setArgFromString; original vtables 0x008D23B0"),
    0x00565866: (86, "generated", "objectTemplate.collisionGroups; console macro executeObjectMethod; original vtables 0x008D23B0"),
    0x005658BC: (141, "generated", "objectTemplate.timeToLive; console macro constructor; original vtables 0x008D2438"),
    0x00565949: (116, "generated", "objectTemplate.timeToLive; console macro executeObjectMethod; original vtables 0x008D2438"),
    0x005659BD: (131, "generated", "objectTemplate.timeToLive; console macro setArgFromString; original vtables 0x008D2438"),
    0x00565A40: (141, "generated", "objectTemplate.size; console macro constructor; original vtables 0x008D24C0"),
    0x00565ACD: (116, "generated", "objectTemplate.size; console macro executeObjectMethod; original vtables 0x008D24C0"),
    0x00565B41: (131, "generated", "objectTemplate.size; console macro setArgFromString; original vtables 0x008D24C0"),
    0x00565BC4: (141, "generated", "objectTemplate.gravityModifier; console macro constructor; original vtables 0x008D2548"),
    0x00565C51: (116, "generated", "objectTemplate.gravityModifier; console macro executeObjectMethod; original vtables 0x008D2548"),
    0x00565CC5: (131, "generated", "objectTemplate.gravityModifier; console macro setArgFromString; original vtables 0x008D2548"),
    0x00565D48: (141, "generated", "objectTemplate.drag; console macro constructor; original vtables 0x008D25D0"),
    0x00565DD5: (116, "generated", "objectTemplate.drag; console macro executeObjectMethod; original vtables 0x008D25D0"),
    0x00565E49: (131, "generated", "objectTemplate.drag; console macro setArgFromString; original vtables 0x008D25D0"),
    0x00565ECC: (133, "generated", "objectTemplate.dragOffset; console macro constructor; original vtables 0x008D2658"),
    0x00565F51: (115, "generated", "objectTemplate.dragOffset; console macro setArgFromString; original vtables 0x008D2658"),
    0x00565FC4: (130, "generated", "objectTemplate.dragOffset; console macro executeObjectMethod; original vtables 0x008D2658"),
    0x00566067: (113, "generated", "objectTemplate.mass; console macro constructor; original vtables 0x008D26E0"),
    0x005660D8: (77, "generated", "objectTemplate.mass; console macro setArgFromString; original vtables 0x008D26E0"),
    0x00566125: (95, "generated", "objectTemplate.mass; console macro executeObjectMethod; original vtables 0x008D26E0"),
    0x00566184: (133, "generated", "objectTemplate.centerOfMassOffset; console macro constructor; original vtables 0x008D2768"),
    0x00566209: (115, "generated", "objectTemplate.centerOfMassOffset; console macro setArgFromString; original vtables 0x008D2768"),
    0x0056627C: (130, "generated", "objectTemplate.centerOfMassOffset; console macro executeObjectMethod; original vtables 0x008D2768"),
    0x0056631F: (133, "generated", "objectTemplate.centerOfCollisionOffset; console macro constructor; original vtables 0x008D27F0"),
    0x005663A4: (115, "generated", "objectTemplate.centerOfCollisionOffset; console macro setArgFromString; original vtables 0x008D27F0"),
    0x00566417: (130, "generated", "objectTemplate.centerOfCollisionOffset; console macro executeObjectMethod; original vtables 0x008D27F0"),
    0x005664BA: (133, "generated", "objectTemplate.inertiaModifier; console macro constructor; original vtables 0x008D2878"),
    0x005665A9: (115, "generated", "objectTemplate.inertiaModifier; console macro setArgFromString; original vtables 0x008D2878"),
    0x0056661C: (130, "generated", "objectTemplate.inertiaModifier; console macro executeObjectMethod; original vtables 0x008D2878"),
    0x005666BF: (113, "generated", "objectTemplate.isSleeping; console macro constructor; original vtables 0x008D2900"),
    0x00566730: (77, "generated", "objectTemplate.isSleeping; console macro setArgFromString; original vtables 0x008D2900"),
    0x005667E1: (113, "generated", "objectTemplate.floaterMod; console macro constructor; original vtables 0x008D2988"),
    0x00566852: (77, "generated", "objectTemplate.floaterMod; console macro setArgFromString; original vtables 0x008D2988"),
    0x0056689F: (95, "generated", "objectTemplate.floaterMod; console macro executeObjectMethod; original vtables 0x008D2988"),
    0x005668FE: (113, "generated", "objectTemplate.otherCollisionLod; console macro constructor; original vtables 0x008D2A10"),
    0x0056696F: (77, "generated", "objectTemplate.otherCollisionLod; console macro setArgFromString; original vtables 0x008D2A10"),
    0x005669BC: (86, "generated", "objectTemplate.otherCollisionLod; console macro executeObjectMethod; original vtables 0x008D2A10"),
    0x00566B96: (138, "generated", "objectTemplate.transparencyGraph; console macro constructor; original vtables 0x008D2B30"),
    0x00566C20: (123, "generated", "objectTemplate.transparencyGraph; console macro setArgFromString; original vtables 0x008D2B30"),
    0x005677AA: (175, "generated", "objectTemplate.mapMaterial; console macro constructor; original vtables 0x008D3090"),
    0x005678B2: (207, "generated", "objectTemplate.mapMaterial; console macro setArgFromString; original vtables 0x008D3090"),
    0x00569EDB: (113, "generated", "objectTemplate.showInFirstPerson; console macro constructor; original vtables 0x008D42A8"),
    0x00569F4C: (77, "generated", "objectTemplate.showInFirstPerson; console macro setArgFromString; original vtables 0x008D42A8"),
    0x00569F99: (74, "generated", "objectTemplate.showInFirstPerson; console macro executeObjectMethod; original vtables 0x008D42A8"),
    0x00569FE3: (113, "generated", "objectTemplate.showInThirdPerson; console macro constructor; original vtables 0x008D4330"),
    0x0056A054: (77, "generated", "objectTemplate.showInThirdPerson; console macro setArgFromString; original vtables 0x008D4330"),
    0x0056A0A1: (74, "generated", "objectTemplate.showInThirdPerson; console macro executeObjectMethod; original vtables 0x008D4330"),
    0x0056A27A: (125, "generated", "objectTemplate.drawOrder; console macro constructor; original vtables 0x008D4448"),
    0x0056A382: (117, "generated", "objectTemplate.drawOrder; console macro setArgFromString; original vtables 0x008D4448"),
    0x0056A691: (125, "generated", "objectTemplate.drawOrder; console macro constructor; original vtables 0x008D4600"),
    0x0056A799: (117, "generated", "objectTemplate.drawOrder; console macro setArgFromString; original vtables 0x008D4600"),
    0x0056A80E: (125, "generated", "objectTemplate.textureName; console macro constructor; original vtables 0x008D4688"),
    0x0056A88B: (120, "generated", "objectTemplate.textureName; console macro executeObjectMethod; original vtables 0x008D4688"),
    0x0056A903: (117, "generated", "objectTemplate.textureName; console macro setArgFromString; original vtables 0x008D4688"),
    0x0056A978: (125, "generated", "objectTemplate.textureName; console macro constructor; original vtables 0x008D4718"),
    0x0056A9F5: (18, "generated", "objectTemplate.animationEnable;objectTemplate.animationFrameCount;objectTemplate.animationFrameCountX;objectTemplate.animationFrameHeight;objectTemplate.animationFrameWidth;objectTemplate.animationPlayOnce;objectTemplate.animationRandomizedStartFrame;objectTemplate.animationSpeed;objectTemplate.pivotOffset;objectTemplate.randomRotation;objectTemplate.randomRotationSpeed;objectTemplate.rotationSpeed;objectTemplate.selfShadowIntensity;objectTemplate.setAnimationFrameHeightRelative;objectTemplate.setAnimationFrameWidthRelative;objectTemplate.textureName; console macro isObjectActive; original vtables 0x008D4718,0x008D54B8,0x008D5540,0x008D55C8,0x008D5650,0x008D56D8,0x008D5760,0x008D57E8,0x008D5870,0x008D58F8,0x008D5980,0x008D6188,0x008D6A88,0x008D6B10,0x008D6CB0,0x008D6D38"),
    0x0056AA07: (120, "generated", "objectTemplate.textureName; console macro executeObjectMethod; original vtables 0x008D4718"),
    0x0056AA7F: (117, "generated", "objectTemplate.textureName; console macro setArgFromString; original vtables 0x008D4718"),
    0x0056AAF4: (125, "generated", "objectTemplate.textureName; console macro constructor; original vtables 0x008D47A0"),
    0x0056AB83: (120, "generated", "objectTemplate.textureName; console macro executeObjectMethod; original vtables 0x008D47A0"),
    0x0056ABFB: (117, "generated", "objectTemplate.textureName; console macro setArgFromString; original vtables 0x008D47A0"),
    0x0056AFAC: (125, "generated", "objectTemplate.geometry; console macro constructor; original vtables 0x008D49F0"),
    0x0056B029: (126, "generated", "objectTemplate.geometry; console macro executeObjectMethod; original vtables 0x008D49F0"),
    0x0056B0A7: (117, "generated", "objectTemplate.geometry; console macro setArgFromString; original vtables 0x008D49F0"),
    0x0056B29E: (113, "generated", "objectTemplate.animationEnable; console macro constructor; original vtables 0x008D4B18"),
    0x0056B30F: (77, "generated", "objectTemplate.animationEnable; console macro setArgFromString; original vtables 0x008D4B18"),
    0x0056B35C: (95, "generated", "objectTemplate.animationEnable; console macro executeObjectMethod; original vtables 0x008D4B18"),
    0x0056B3BB: (113, "generated", "objectTemplate.animationPlayOnce; console macro constructor; original vtables 0x008D4BA0"),
    0x0056B42C: (77, "generated", "objectTemplate.animationPlayOnce; console macro setArgFromString; original vtables 0x008D4BA0"),
    0x0056B479: (95, "generated", "objectTemplate.animationPlayOnce; console macro executeObjectMethod; original vtables 0x008D4BA0"),
    0x0056B4D8: (113, "generated", "objectTemplate.animationSpeed; console macro constructor; original vtables 0x008D4C38"),
    0x0056B549: (77, "generated", "objectTemplate.animationSpeed; console macro setArgFromString; original vtables 0x008D4C38"),
    0x0056B596: (87, "generated", "objectTemplate.animationSpeed; console macro executeObjectMethod; original vtables 0x008D4C38"),
    0x0056B811: (113, "generated", "objectTemplate.setAnimationFrameWidthRelative; console macro constructor; original vtables 0x008D4DD0"),
    0x0056B882: (77, "generated", "console macro setArgFromString; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D4DD0"),
    0x0056B8CF: (43, "generated", "console macro executeObjectMethod; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D4DD0"),
    0x0056B8FA: (113, "generated", "console macro constructor; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D4E58"),
    0x0056B96B: (77, "generated", "console macro setArgFromString; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D4E58"),
    0x0056B9B8: (43, "generated", "console macro executeObjectMethod; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D4E58"),
    0x0056B9E3: (113, "generated", "console macro constructor; objectTemplate.animationRandomizedStartFrame; original table examples 0x008D4EE0"),
    0x0056BA54: (77, "generated", "console macro setArgFromString; objectTemplate.animationRandomizedStartFrame; original table examples 0x008D4EE0"),
    0x0056BAA1: (95, "generated", "console macro executeObjectMethod; objectTemplate.animationRandomizedStartFrame; original table examples 0x008D4EE0"),
    0x0056BB00: (113, "generated", "console macro constructor; objectTemplate.animationFrameCount; original table examples 0x008D4F68"),
    0x0056BB71: (77, "generated", "console macro setArgFromString; objectTemplate.animationFrameCount; original table examples 0x008D4F68"),
    0x0056BC12: (113, "generated", "console macro constructor; objectTemplate.animationFrameCountX; original table examples 0x008D4FF0"),
    0x0056BC83: (77, "generated", "console macro setArgFromString; objectTemplate.animationFrameCountX; original table examples 0x008D4FF0"),
    0x0056BD24: (113, "generated", "console macro constructor; objectTemplate.animationEnable; original table examples 0x008D5078"),
    0x0056BD95: (77, "generated", "console macro setArgFromString; objectTemplate.animationEnable; original table examples 0x008D5078"),
    0x0056BDE2: (95, "generated", "console macro executeObjectMethod; objectTemplate.animationEnable; original table examples 0x008D5078"),
    0x0056BE41: (113, "generated", "console macro constructor; objectTemplate.animationSpeed; original table examples 0x008D5100"),
    0x0056BEB2: (77, "generated", "console macro setArgFromString; objectTemplate.animationSpeed; original table examples 0x008D5100"),
    0x0056BEFF: (87, "generated", "console macro executeObjectMethod; objectTemplate.animationSpeed; original table examples 0x008D5100"),
    0x0056C17A: (113, "generated", "console macro constructor; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D5298"),
    0x0056C1EB: (77, "generated", "console macro setArgFromString; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D5298"),
    0x0056C238: (43, "generated", "console macro executeObjectMethod; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D5298"),
    0x0056C263: (113, "generated", "console macro constructor; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D5320"),
    0x0056C2D4: (77, "generated", "console macro setArgFromString; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D5320"),
    0x0056C321: (43, "generated", "console macro executeObjectMethod; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D5320"),
    0x0056C34C: (113, "generated", "console macro constructor; objectTemplate.animationFrameCount; original table examples 0x008D53A8"),
    0x0056C3BD: (77, "generated", "console macro setArgFromString; objectTemplate.animationFrameCount; original table examples 0x008D53A8"),
    0x0056C40A: (84, "generated", "console macro executeObjectMethod; objectTemplate.animationFrameCount; original table examples 0x008D53A8"),
    0x0056C45E: (113, "generated", "console macro constructor; objectTemplate.animationFrameCountX; original table examples 0x008D5430"),
    0x0056C4CF: (77, "generated", "console macro setArgFromString; objectTemplate.animationFrameCountX; original table examples 0x008D5430"),
    0x0056C51C: (84, "generated", "console macro executeObjectMethod; objectTemplate.animationFrameCountX; original table examples 0x008D5430"),
    0x0056C570: (113, "generated", "console macro constructor; objectTemplate.animationEnable; original table examples 0x008D54B8"),
    0x0056C5E1: (77, "generated", "console macro setArgFromString; objectTemplate.animationEnable; original table examples 0x008D54B8"),
    0x0056C62E: (95, "generated", "console macro executeObjectMethod; objectTemplate.animationEnable; original table examples 0x008D54B8"),
    0x0056C68D: (113, "generated", "console macro constructor; objectTemplate.animationPlayOnce; original table examples 0x008D5540"),
    0x0056C6FE: (77, "generated", "console macro setArgFromString; objectTemplate.animationPlayOnce; original table examples 0x008D5540"),
    0x0056C74B: (95, "generated", "console macro executeObjectMethod; objectTemplate.animationPlayOnce; original table examples 0x008D5540"),
    0x0056C7AA: (113, "generated", "console macro constructor; objectTemplate.animationSpeed; original table examples 0x008D55C8"),
    0x0056C81B: (77, "generated", "console macro setArgFromString; objectTemplate.animationSpeed; original table examples 0x008D55C8"),
    0x0056C868: (87, "generated", "console macro executeObjectMethod; objectTemplate.animationSpeed; original table examples 0x008D55C8"),
    0x0056CAE3: (113, "generated", "console macro constructor; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D5760"),
    0x0056CB54: (77, "generated", "console macro setArgFromString; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D5760"),
    0x0056CBA1: (43, "generated", "console macro executeObjectMethod; objectTemplate.setAnimationFrameWidthRelative; original table examples 0x008D5760"),
    0x0056CBCC: (113, "generated", "console macro constructor; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D57E8"),
    0x0056CC3D: (77, "generated", "console macro setArgFromString; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D57E8"),
    0x0056CC8A: (43, "generated", "console macro executeObjectMethod; objectTemplate.setAnimationFrameHeightRelative; original table examples 0x008D57E8"),
    0x0056CCB5: (113, "generated", "console macro constructor; objectTemplate.animationRandomizedStartFrame; original table examples 0x008D5870"),
    0x0056CD26: (77, "generated", "console macro setArgFromString; objectTemplate.animationRandomizedStartFrame; original table examples 0x008D5870"),
    0x0056CD73: (95, "generated", "console macro executeObjectMethod; objectTemplate.animationRandomizedStartFrame; original table examples 0x008D5870"),
    0x0056CDD2: (113, "generated", "console macro constructor; objectTemplate.animationFrameCount; original table examples 0x008D58F8"),
    0x0056CE43: (77, "generated", "console macro setArgFromString; objectTemplate.animationFrameCount; original table examples 0x008D58F8"),
    0x0056CE90: (84, "generated", "console macro executeObjectMethod; objectTemplate.animationFrameCount; original table examples 0x008D58F8"),
    0x0056CEE4: (113, "generated", "console macro constructor; objectTemplate.animationFrameCountX; original table examples 0x008D5980"),
    0x0056CF55: (77, "generated", "console macro setArgFromString; objectTemplate.animationFrameCountX; original table examples 0x008D5980"),
    0x0056CFA2: (84, "generated", "console macro executeObjectMethod; objectTemplate.animationFrameCountX; original table examples 0x008D5980"),
    0x0056CFF6: (113, "generated", "console macro constructor; objectTemplate.timeToLive; original table examples 0x008D5A08"),
    0x0056D067: (77, "generated", "console macro setArgFromString; objectTemplate.timeToLive; original table examples 0x008D5A08"),
    0x0056D677: (88, "generated", "console macro getReturnValueAsString; 8 folded console owners; original table examples 0x00897F30,0x008D2B30,0x008D3920"),
    0x0056D7B8: (138, "generated", "console macro constructor; objectTemplate.transparencyGraph; original table examples 0x008D5D80"),
    0x0056D842: (123, "generated", "console macro setArgFromString; objectTemplate.transparencyGraph; original table examples 0x008D5D80"),
    0x0056D92B: (138, "generated", "console macro constructor; objectTemplate.transparencyGraph; original table examples 0x008D5E08"),
    0x0056D9B5: (123, "generated", "console macro setArgFromString; objectTemplate.transparencyGraph; original table examples 0x008D5E08"),
    0x0056DEF2: (113, "generated", "console macro constructor; objectTemplate.selfShadowIntensity; original table examples 0x008D60F0"),
    0x0056DF63: (77, "generated", "console macro setArgFromString; objectTemplate.selfShadowIntensity; original table examples 0x008D60F0"),
    0x0056DFB0: (87, "generated", "console macro executeObjectMethod; objectTemplate.selfShadowIntensity; original table examples 0x008D60F0"),
    0x0056E007: (113, "generated", "console macro constructor; objectTemplate.selfShadowIntensity; original table examples 0x008D6188"),
    0x0056E078: (77, "generated", "console macro setArgFromString; objectTemplate.selfShadowIntensity; original table examples 0x008D6188"),
    0x0056E0C5: (87, "generated", "console macro executeObjectMethod; objectTemplate.selfShadowIntensity; original table examples 0x008D6188"),
    0x0056E437: (113, "generated", "console macro constructor; objectTemplate.randomSize; original table examples 0x008D63D8"),
    0x0056E4A8: (77, "generated", "console macro setArgFromString; objectTemplate.randomSize; original table examples 0x008D63D8"),
    0x0056E4F5: (75, "generated", "console macro executeObjectMethod; objectTemplate.randomSize; original table examples 0x008D63D8"),
    0x0056E5CA: (12, "generated", "console macro isObjectActive; 12 folded console owners; original table examples 0x008D3488,0x008D5B28,0x008D5BC8"),
    0x0056E8E5: (133, "generated", "console macro constructor; objectTemplate.randomRotationSpeed; original table examples 0x008D6628"),
    0x0056E96A: (115, "generated", "console macro setArgFromString; objectTemplate.randomRotationSpeed; original table examples 0x008D6628"),
    0x0056E9DD: (154, "generated", "console macro executeObjectMethod; objectTemplate.randomRotationSpeed; original table examples 0x008D6628"),
    0x0056EA77: (133, "generated", "console macro constructor; objectTemplate.rotationSpeed; original table examples 0x008D66C0"),
    0x0056EAFC: (115, "generated", "console macro setArgFromString; objectTemplate.rotationSpeed; original table examples 0x008D66C0"),
    0x0056EB6F: (154, "generated", "console macro executeObjectMethod; objectTemplate.rotationSpeed; original table examples 0x008D66C0"),
    0x0056EC09: (133, "generated", "console macro constructor; objectTemplate.randomRotationSpeed; original table examples 0x008D6758"),
    0x0056EC8E: (115, "generated", "console macro setArgFromString; objectTemplate.randomRotationSpeed; original table examples 0x008D6758"),
    0x0056ED01: (154, "generated", "console macro executeObjectMethod; objectTemplate.randomRotationSpeed; original table examples 0x008D6758"),
    0x0056ED9B: (133, "generated", "console macro constructor; objectTemplate.rotationSpeed; original table examples 0x008D67E0"),
    0x0056EE20: (115, "generated", "console macro setArgFromString; objectTemplate.rotationSpeed; original table examples 0x008D67E0"),
    0x0056EE93: (154, "generated", "console macro executeObjectMethod; objectTemplate.rotationSpeed; original table examples 0x008D67E0"),
    0x0056EF2D: (113, "generated", "console macro constructor; objectTemplate.randomRotationSpeed; original table examples 0x008D6868"),
    0x0056EF9E: (77, "generated", "console macro setArgFromString; objectTemplate.randomRotationSpeed; original table examples 0x008D6868"),
    0x0056EFEB: (87, "generated", "console macro executeObjectMethod; objectTemplate.randomRotationSpeed; original table examples 0x008D6868"),
    0x0056F042: (113, "generated", "console macro constructor; objectTemplate.rotationSpeed; original table examples 0x008D68F0"),
    0x0056F0B3: (77, "generated", "console macro setArgFromString; objectTemplate.rotationSpeed; original table examples 0x008D68F0"),
    0x0056F100: (87, "generated", "console macro executeObjectMethod; objectTemplate.rotationSpeed; original table examples 0x008D68F0"),
    0x0056F157: (133, "generated", "console macro constructor; objectTemplate.randomRotation; original table examples 0x008D6978"),
    0x0056F1DC: (115, "generated", "console macro setArgFromString; objectTemplate.randomRotation; original table examples 0x008D6978"),
    0x0056F24F: (154, "generated", "console macro executeObjectMethod; objectTemplate.randomRotation; original table examples 0x008D6978"),
    0x0056F2E9: (133, "generated", "console macro constructor; objectTemplate.randomRotation; original table examples 0x008D6A00"),
    0x0056F36E: (115, "generated", "console macro setArgFromString; objectTemplate.randomRotation; original table examples 0x008D6A00"),
    0x0056F3E1: (154, "generated", "console macro executeObjectMethod; objectTemplate.randomRotation; original table examples 0x008D6A00"),
    0x0056F47B: (113, "generated", "console macro constructor; objectTemplate.randomRotationSpeed; original table examples 0x008D6A88"),
    0x0056F4EC: (77, "generated", "console macro setArgFromString; objectTemplate.randomRotationSpeed; original table examples 0x008D6A88"),
    0x0056F539: (87, "generated", "console macro executeObjectMethod; objectTemplate.randomRotationSpeed; original table examples 0x008D6A88"),
    0x0056F590: (113, "generated", "console macro constructor; objectTemplate.rotationSpeed; original table examples 0x008D6B10"),
    0x0056F601: (77, "generated", "console macro setArgFromString; objectTemplate.rotationSpeed; original table examples 0x008D6B10"),
    0x0056F64E: (87, "generated", "console macro executeObjectMethod; objectTemplate.rotationSpeed; original table examples 0x008D6B10"),
    0x0056F6A5: (113, "generated", "console macro constructor; objectTemplate.randomRotation; original table examples 0x008D6B98"),
    0x0056F716: (77, "generated", "console macro setArgFromString; objectTemplate.randomRotation; original table examples 0x008D6B98"),
    0x0056F763: (87, "generated", "console macro executeObjectMethod; objectTemplate.randomRotation; original table examples 0x008D6B98"),
    0x0056F7BA: (128, "generated", "console macro constructor; objectTemplate.pivotOffset; original table examples 0x008D6C20"),
    0x0056F83A: (107, "generated", "console macro setArgFromString; objectTemplate.pivotOffset; original table examples 0x008D6C20"),
    0x0056F8A5: (117, "generated", "console macro executeObjectMethod; objectTemplate.pivotOffset; original table examples 0x008D6C20"),
    0x0056F91A: (113, "generated", "console macro constructor; objectTemplate.randomRotation; original table examples 0x008D6CB0"),
    0x0056F98B: (77, "generated", "console macro setArgFromString; objectTemplate.randomRotation; original table examples 0x008D6CB0"),
    0x0056F9D8: (87, "generated", "console macro executeObjectMethod; objectTemplate.randomRotation; original table examples 0x008D6CB0"),
    0x0056FA2F: (128, "generated", "console macro constructor; objectTemplate.pivotOffset; original table examples 0x008D6D38"),
    0x0056FAAF: (107, "generated", "console macro setArgFromString; objectTemplate.pivotOffset; original table examples 0x008D6D38"),
    0x0056FB1A: (117, "generated", "console macro executeObjectMethod; objectTemplate.pivotOffset; original table examples 0x008D6D38"),
    0x005712B8: (141, "generated", "console macro constructor; objectTemplate.timeToLive; original table examples 0x008D79A8"),
    0x00571357: (116, "generated", "console macro executeObjectMethod; objectTemplate.timeToLive; original table examples 0x008D79A8"),
    0x005713CB: (131, "generated", "console macro setArgFromString; objectTemplate.timeToLive; original table examples 0x008D79A8"),
    0x005718B8: (113, "generated", "console macro constructor; objectTemplate.startAtCreation; original table examples 0x008D7C90"),
    0x00571929: (77, "generated", "console macro setArgFromString; objectTemplate.startAtCreation; original table examples 0x008D7C90"),
    0x00573FC6: (14, "generated", "console macro getObjectRange; 564 folded console owners; original table examples 0x008C83A0,0x008C8438,0x008C84D0"),
    0x0057620A: (113, "generated", "console macro constructor; objectTemplate.lodDistance; original table examples 0x008D9F00"),
    0x0057627B: (77, "generated", "console macro setArgFromString; objectTemplate.lodDistance; original table examples 0x008D9F00"),
    0x0057C0C1: (17, "generated", "console macro getReturnValueAsString; 42 folded console owners; original table examples 0x008C84D0,0x008C8568,0x008C88F0"),
    0x0057CA7F: (113, "generated", "console macro constructor; objectTemplate.dragModifier; original table examples 0x008DD5D0"),
    0x0057CAF0: (77, "generated", "console macro setArgFromString; objectTemplate.dragModifier; original table examples 0x008DD5D0"),
    0x0057E5C4: (113, "generated", "console macro constructor; objectTemplate.startDelay; original table examples 0x008DE3B0"),
    0x0057E635: (77, "generated", "console macro setArgFromString; objectTemplate.startDelay; original table examples 0x008DE3B0"),
    0x0057EF3B: (113, "generated", "console macro constructor; objectTemplate.startDelay; original table examples 0x008DE858"),
    0x0057EFAC: (77, "generated", "console macro setArgFromString; objectTemplate.startDelay; original table examples 0x008DE858"),
    0x00583EC0: (113, "generated", "console macro constructor; objectTemplate.setMinSpawnHeight; original table examples 0x008E1018"),
    0x00583F31: (77, "generated", "console macro setArgFromString; objectTemplate.setMinSpawnHeight; original table examples 0x008E1018"),
    0x00583F7E: (113, "generated", "console macro constructor; objectTemplate.setMinSpawnHeight; original table examples 0x008E10B0"),
    0x00583FEF: (77, "generated", "console macro setArgFromString; objectTemplate.setMinSpawnHeight; original table examples 0x008E10B0"),
    0x0058403C: (55, "generated", "console macro executeObjectMethod; objectTemplate.setMinSpawnHeight; original table examples 0x008E1018,0x008E10B0"),
    0x0058DE30: (111, "library", "list<4-byte handler>::sentinel allocation;operator new12,self-link first two fields,EH cleanup;returns node."),
    0x0058DEC0: (105, "library", "list<4-byte handler>::node allocation;new12,next/prev fromargs,copy pointed payloadword,EH cleanup."),
    0x0058E600: (104, "library", "list checked-size increment;limit05555555,current size+8,throw length_error(list<T> too long) onoverflow,else addcount."),
    0x0058E880: (35, "library", "list<48-byte value>::node constructor;copy next/prev pointers,then copy payload atnode+8 via58E810. Helper58E810 copies scalar/byte/three refcounted weak blocks/nested payload/scalars;exact element spelling is unproven but node template structure is explicit."),
    0x005911E0: (73, "library", "deque length-error helper;string deque<T> too long,length_error construction,CxxThrowException typeinfo9508EC."),
    0x00591540: (77, "library", "vector<8-byte value> allocation;zero pointer triple;zero countfalse;max1FFFFFFF;allocatecount*8,setbegin/end/cap,returntrue."),
    0x00592090: (337, "library", "deque<4-byte pointer>::grow map;max0FFFFFFF,half-growth/min8;copy split circular map,zero newslots,freeold and rebase. Complete raw tail read after falsely noreturn free."),
    0x005923F0: (117, "library", "deque<4-byte pointer>::push_back;blocksize4,map growth threshold,wrapindex,allocate16-byte block ifnull,copyvalue,increment size."),
    0x005A95E0: (52, "library", "vector<4-byte scalar>::erase;memmove suffix toward erased element,decrement end4,returnposition."),
    0x005AA9F0: (37, "library", "vector<12-byte value>::erase;copy suffix via5A84E0,decrementend12,write caller iterator result."),
    0x005C1FB0: (45, "library", "map<4-byte key,4-byte value>::erase subtree;isnil15,recursive right/iterated left,deallocate nodes;complete raw tail after falsely noreturn free."),
    0x005C33B0: (176, "library", "map<4-byte key,4-byte value>::erase range;whole-tree fastpath resets sentinel andcount;otherwise iterator increment,erase63AB30,returnstop."),
    0x005C43D0: (105, "library", "list<4-byte pointer>::node allocation;new12,next/prev/payload,EH cleanup."),
    0x005C44E0: (104, "library", "list<4-byte pointer> checked-size increment;max3FFFFFFF,throw list<T> too long else addcount."),
    0x005DD160: (341, "library", "map<signed int,4-byte value>::hinted insert;begin/end/interior order/predecessor/successor checks;insert5D61E0 or fallback5D7280."),
    0x005DDFA0: (113, "library", "map<signed int,4-byte value>::operator[];lower_bound,isnil15;existingmapped+10 else construct pair(key,0),hintinsert5DD160."),
    0x005E2EA0: (31, "generated", "NovintHFX::EnvelopeEffectParams; scalar deleting destructor; Call imported NovintHFX::BaseEffectParams destructor;flag&1 conditional delete;returnthis. Original import identifies SDK base;compiler-generated deleting wrapper retained even though Falcon is archived."),
    0x005EC400: (309, "library", "vector<8-byte value>::assignment;self,empty,shorter-copy,reuse-with-uninitialized-tail,and reallocation branches;size division8,maxallocator591540. Complete raw tail read."),
    0x005FDD90: (98, "library", "map<signed int,28-byte value>::find;lower_bound,key compare,returnnode orsentinel in caller result;isnil2D."),
    0x005FF6F0: (25, "library", "allocator<8-byte value>::construct;nonnull destination copytwo words;null skips construction."),
    0x005FF710: (104, "library", "uninitialized_copy<12-byte value>;source stride12,destinationstride12,construct5A8520,count/EHcleanup,returnend."),
    0x005FFB20: (29, "library", "uninitialized-copy iterator adapter<12-byte value>;load arguments,forward sourcebegin/end,destination to5FF710."),
    0x00606950: (40, "generated", "DefaultZoomCompTemplate; scalar deleting destructor; Restore primary8F59B8/secondary8F58F8;call67CDB0 base/string-vector teardown;flag&1 controls delete;returnthis. Compiler deletion wrapper,not a separate authored method."),
    0x00607670: (45, "generated", "WeakPtr; copy assignment (element type unresolved); Retain incoming control first;release old control and delete atzero;storeincoming;returnthis. Typed weak-block assignment specialization;no self-equality guard. Body cannot expose pointee spelling."),
    # Feature ranges omit instructions after the export's erroneous noreturn delete.
    # These sizes validate that export; the full raw bodies were reviewed as well.
    0x0067CCA0: (49, "generated", "Scalar deleting mutex-wrapper destructor; raw span52: restore908B68, close handle+4, base68C1E0, flag&1 delete, returnthis/ret4. Feature ranges omit three-byte delete-call stack cleanup."),
    0x0069119B: (44, "library", "map subtree erase; raw span53: recursive right/iterative left, free24-byte nodes until sentinel+15. Feature ranges omit nine bytes following delete."),
    0x006911F5: (588, "library", "map single-node erase; raw span618: validate, successor transplant, red-black repair/rotations, free/decrement/returniterator. Feature ranges omit delete-following instructions; full objdump branches reviewed."),
    0x0069835E: (33, "library", "map destructor; raw span45: full-range erase691485, free sentinel, return. Feature ranges omit12 bytes following delete."),
    0x006AC050: (36, "library", "list<pointer>::clear; raw span45: restore sentinel/size, free all nodes in loop. Feature ranges omit nine-byte delete continuation."),
    0x006AC0C2: (16, "library", "list<pointer> destructor; raw span23: clear6AC050, free sentinel, return. Feature ranges omit seven-byte delete continuation."),
    0x006BD370: (59, "generated", "NetClient scalar deleting destructor; raw span62: restore9135F0, shutDown6BC0B0, string+13C and PacketFilter destruction, flag&1 delete, returnthis/ret4. Feature ranges omit three-byte delete-call stack cleanup."),
    0x00690D39: (69, 'library', 'map<InputDeviceFlags,IInputDevice*> left rotation;parent/child/sentinel rewiring,24-byte node,isnil+15.'),
    0x00690D7E: (71, 'library', 'map<InputDeviceFlags,IInputDevice*> right rotation;matching symmetric parent/child/sentinel rewiring,isnil+15.'),
    0x00690DC5: (54, 'library', 'map iterator increment;right-subtree minimum else ascend right-parent links until successor;sentinel+15.'),
    0x00691113: (117, 'library', 'map node allocation24;zero three links;exception cleanup;black/color+14 and isnil+15 initialized.'),
    0x006911D0: (37, 'library', 'map empty construction;allocate sentinel691113,setisnil+15,self-links/root/min/max,size0.'),
    0x0069145F: (38, 'library', 'map clear;erase root69119B;restore sentinel root/min/max self-links and size0.'),
    0x00691485: (83, 'library', 'map range erase;full-range shortcutclear69145F else increment690DC5/singleerase6911F5;return resulting iterator.'),
    0x006A4FB0: (111, 'library', 'list<40-byte Falcon sample> sentinel allocation48;forward/backward self-links,EH cleanup.'),
    0x006A5040: (109, 'library', 'list<40-byte Falcon sample> node allocation48;construct links/payload by6BB4D0,EH cleanup.'),
    0x006A5150: (121, 'library', 'deque<double>::push_back;growmap5B9070 when needed,16-byte block allocation,two elements/block,copy8 and incrementcount.'),
    0x006ABFE6: (87, 'library', 'list<four-byte pointer> sentinel allocation12;forward/backwardself-links,EH frame83D6C0.'),
    0x006AC0D9: (19, 'library', 'list<four-byte pointer> empty constructor;allocate6ABFE6 sentinel and size0.'),
    0x006ADD10: (56, 'library', 'allocator/list node constructor<DIDEVICEOBJECTDATA>;copy two links and five payload words;20-byte payload,ret0C. Original6AE2B0 node allocation calls this constructor;not a KeyboardDevice member.'),
    0x006AE220: (111, 'library', 'list<DIDEVICEOBJECTDATA> sentinel allocation28;selflink forward/backward with EH cleanup.'),
    0x006AE2B0: (109, 'library', 'list<DIDEVICEOBJECTDATA> node allocation28;construct links and20-byte payload,EH cleanup.'),
    0x006AE340: (100, 'library', 'list<DIDEVICEOBJECTDATA> size increment;max_size0x9249249 length-error diagnostic/throw else addcount.'),
    0x006AE4C0: (53, 'library', 'list<DIDEVICEOBJECTDATA>::push_back;allocate node6AE2B0 at end,checkedincrement6AE340,link previous and sentinel.'),
    0x006BBFC0: (78, 'library', 'push_heap<uint32>;parent=(hole-1)/2,unsigned comparisons,copy parents down thenstorevalue.'),
    0x006BC010: (148, 'library', 'rotate<uint32> random-access;gcd cycles from distances,exchange four-byte elements and wrapiterators.'),
    0x006BC910: (76, 'library', 'adjust_heap<uint32>;choose greaterchild unsigned,movechild tohole,then push_heap6BBFC0.'),
    0x006BD1A0: (305, 'library', 'sort median guess<uint32>;three-element median below41;otherwise eighth-spaced ninther thenmedian-of-three,unsigned swaps.'),
    0x006BD2E0: (139, 'library', 'make_heap<uint32>;bottom-up greaterchild moves then6BBFC0 pushback savedvalue.'),
    0x006BDBC0: (328, 'library', 'sort partition-by-median<uint32>;6BD1A0 median,three-way equal partition,swaps,end iterator pair.'),
    0x006BDD10: (111, 'library', 'insertion_sort<uint32>;scan insertion position using unsigned comparison,rotate6BC010 for displacement.'),
    0x0065AE80: (84, 'generated', 'VehicleHudInfo::VehicleHudInfo; implicit special member; string/container member construction or teardown'),
    0x0065BA80: (109, 'generated', 'WeaponHudIcons::WeaponHudIcons; implicit special member; string/container member construction or teardown'),
    0x0065BAF0: (108, 'generated', 'WeaponHudIcons::~WeaponHudIcons; implicit special member; string/container member construction or teardown'),
    0x0065D200: (147, 'generated', 'HelpHudInfo::HelpHudInfo; implicit special member; string/container member construction or teardown'),
    0x0065D2A0: (147, 'generated', 'HelpHudInfo::~HelpHudInfo; implicit special member; string/container member construction or teardown'),
    0x006BDFC0: (61, 'generated', 'std::sort<int*> heap-sort tail; implicit special member; string/container member construction or teardown'),
    0x006BE000: (192, 'generated', 'std::sort<int*> introsort; template calls established STL specialization'),
    0x006CF2D0: (51, 'generated', 'std::map<InputDeviceFlags,IInputDevice*> tree node constructor; placement/node construction; null guard or link/payload stores'),
    0x006CF310: (117, 'generated', 'std::map<InputDeviceFlags,IInputDevice*> tree node allocation; container allocation; EH frame and node initialization'),
    0x006CF550: (447, 'generated', 'std::map<InputDeviceFlags,IInputDevice*> tree insertion/rebalance; tree template; parent/left/right links and nil-sentinel tests'),
    0x006CF740: (185, 'generated', 'std::map<InputDeviceFlags,IInputDevice*> tree unique insertion; tree template; parent/left/right links and nil-sentinel tests'),
    0x006DEC27: (27, 'generated', 'heightmap console registration helper; console macro list registration; address of argument to list push'),
    0x006DF069: (113, 'generated', 'heightmapcluster.create::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x006DF0DA: (56, 'generated', 'heightmapcluster.create::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x006DF112: (117, 'generated', 'heightmapcluster.create::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x006DF825: (173, 'generated', 'heightmapcluster.smoothEdges::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x006DF8D2: (191, 'generated', 'heightmapcluster.smoothEdges::setArgFromString; implicit special member; string/container member construction or teardown'),
    0x006DF991: (55, 'generated', 'heightmapcluster.smoothEdges::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x006DFA1A: (12, 'generated', 'heightmapcluster.importSurroundingRawHeightMap::isObjectActive; heightmapcluster.smoothEdges::isObjectActive; heightmapcluster.stitchEdges::isObjectActive; console macro isObjectActive; exact registered constructor/vtable slot'),
    0x006DFA42: (140, 'generated', 'heightmap.setSize::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x006DFACE: (135, 'generated', 'heightmap.setSize::setArgFromString; implicit special member; string/container member construction or teardown'),
    0x006DFB55: (44, 'generated', 'heightmap.setSize::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x006E00E5: (12, 'generated', 'heightmap.setSize::isObjectActive; heightmap.setScale::isObjectActive; heightmap.setBitResolution::isObjectActive; heightmap.loadHeightData::isObjectActive; heightmap.setModified::isObjectActive; heightmap.setMaterialScale::isObjectActive; heightmap.loadMaterialData::isObjectActive; console macro isObjectActive; exact registered constructor/vtable slot'),
    0x0071003C: (87, 'generated', 'std::list<pair<uint,string>> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007100C6: (24, 'generated', 'world console registration helper; console macro list registration; address of argument to list push'),
    0x00712AD8: (49, 'generated', 'LocalActiveObject flag-set specialization; flag template; Boolean selects set/clear mask; virtual updateFlags'),
    0x00713BF0: (28, 'generated', 'LocalActiveObjectTemplate flag-get specialization; flag template; virtual flags query and masked Boolean return'),
    0x00713C0C: (46, 'generated', 'LocalActiveObjectTemplate flag-set specialization; flag template; Boolean selects set/clear mask; virtual updateFlags'),
    0x007146CE: (77, 'generated', 'objectTemplate.castsDynamicShadow::setArgFromString; implicit special member; string/container member construction or teardown'),
    0x0071471B: (135, 'generated', 'objectTemplate.castsDynamicShadow::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00714BE7: (113, 'generated', 'Player.active::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00714CB0: (77, 'generated', 'Player.active::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00714CFD: (76, 'generated', 'Player.active::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00714E21: (61, 'generated', 'Player.list::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00714F52: (117, 'generated', 'Player.saveAll::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00715AD8: (19, 'generated', 'TU static-list initialize/finalize helper; console macro static-list registration/unregistration'),
    0x00715AEB: (19, 'generated', 'TU static-list initialize/finalize helper; console macro static-list registration/unregistration'),
    0x007160E2: (19, 'generated', 'TU static-list initialize/finalize helper; console macro static-list registration/unregistration'),
    0x007160F5: (19, 'generated', 'TU static-list initialize/finalize helper; console macro static-list registration/unregistration'),
    0x00716191: (19, 'generated', 'TU static-list initialize/finalize helper; console macro static-list registration/unregistration'),
    0x007161A4: (19, 'generated', 'TU static-list initialize/finalize helper; console macro static-list registration/unregistration'),
    0x007161B7: (27, 'generated', 'tool console registration helper; console macro list registration; address of argument to list push'),
    0x007161D2: (182, 'generated', 'Object.create::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00716288: (292, 'generated', 'Object.create::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x007163AC: (209, 'generated', 'Object.create::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x0071647D: (119, 'generated', 'Object.active::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x007164F4: (98, 'generated', 'Object.active::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x007166EC: (116, 'generated', 'Object.delete::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00716760: (98, 'generated', 'Object.delete::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00716814: (94, 'generated', 'Object.list::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00716A03: (128, 'generated', 'Object.listObjectsOfTemplate::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00716A83: (98, 'generated', 'Object.listObjectsOfTemplate::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00716AE5: (105, 'generated', 'Object.listObjectsOfTemplate::executeObjectMethod; Editor.listObjectsOfTemplate::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00716B4E: (116, 'generated', 'Object.start::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00716BC2: (98, 'generated', 'Object.start::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00716C24: (60, 'generated', 'Object.start::executeObjectMethod; Editor.start::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00716C60: (116, 'generated', 'Object.stop::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00716CD4: (98, 'generated', 'Object.stop::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00716D36: (60, 'generated', 'Object.stop::executeObjectMethod; Editor.stop::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00716F96: (116, 'generated', 'Object.saveAll::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00717084: (117, 'generated', 'Object.saveAll::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00717459: (119, 'generated', 'ObjectTemplate.active::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x007174D0: (98, 'generated', 'ObjectTemplate.active::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x0071785B: (116, 'generated', 'ObjectTemplate.delete::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x007178CF: (98, 'generated', 'ObjectTemplate.delete::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00717AAC: (126, 'generated', 'ObjectTemplate.list::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00717B2A: (168, 'generated', 'ObjectTemplate.list::executeObjectMethod; Editor.listTemplates::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00717BD2: (117, 'generated', 'ObjectTemplate.list::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00717E10: (116, 'generated', 'ObjectTemplate.save::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00717E84: (98, 'generated', 'ObjectTemplate.save::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00717EE6: (158, 'generated', 'ObjectTemplate.save::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x007186E9: (168, 'generated', 'Editor.saveSpawners::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00718791: (191, 'generated', 'Editor.saveSpawners::setArgFromString; implicit special member; string/container member construction or teardown'),
    0x00718850: (66, 'generated', 'Editor.saveSpawners::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00718C9A: (126, 'generated', 'Editor.listTemplates::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00718D18: (117, 'generated', 'Editor.listTemplates::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00718D8D: (114, 'generated', 'Editor.setActiveObject::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00718DFF: (98, 'generated', 'Editor.setActiveObject::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00718E61: (60, 'generated', 'Editor.setActiveObject::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00718E9D: (114, 'generated', 'Editor.setActiveObjectTemplate::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00718F0F: (98, 'generated', 'Editor.setActiveObjectTemplate::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00718F71: (57, 'generated', 'Editor.setActiveObjectTemplate::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x00719465: (128, 'generated', 'Editor.listObjectsOfTemplate::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x007194E5: (98, 'generated', 'Editor.listObjectsOfTemplate::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x00719547: (116, 'generated', 'Editor.start::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x007195BB: (98, 'generated', 'Editor.start::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x0071961D: (116, 'generated', 'Editor.stop::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x00719691: (98, 'generated', 'Editor.stop::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x0071AA6F: (113, 'generated', 'Editor.createNewLayer::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x0071AAE0: (62, 'generated', 'Editor.createNewLayer::executeObjectMethod; console macro executeObjectMethod; exact registered constructor/vtable slot'),
    0x0071AB1E: (117, 'generated', 'Editor.createNewLayer::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x0071AB93: (113, 'generated', 'Editor.createNewLayer::constructor; console macro constructor; exact registered constructor/vtable slot'),
    0x0071AC04: (117, 'generated', 'Editor.createNewLayer::setArgFromString; console macro setArgFromString; exact registered constructor/vtable slot'),
    0x007359F0: (31, 'generated', 'std::vector<MIXERLINEA>::size; container size; null-begin check and byte-distance/stride'),
    0x00735A10: (43, 'generated', 'std::vector<MIXERLINEA>::fill; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00736260: (49, 'generated', 'std::vector<MIXERLINEA>::copy_backward; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007362A0: (28, 'generated', 'std::vector<MIXERLINEA>::construct; container template; guarded member/element construction'),
    0x007362C0: (113, 'generated', 'std::vector<MIXERLINEA>::uninitialized_copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00736340: (107, 'generated', 'std::vector<MIXERLINEA>::uninitialized_fill_n; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007363C0: (27, 'generated', 'std::vector<MIXERLINEA>::uninitialized_copy wrapper; STL template wrapper; calls independently checked element algorithm'),
    0x007363E0: (50, 'generated', 'std::vector<MIXERLINEA>::uninitialized_fill_n wrapper; STL template wrapper; calls independently checked element algorithm'),
    0x007366E0: (114, 'generated', 'std::vector<MIXERLINEA>::insert; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00736760: (134, 'generated', 'std::vector<MIXERLINEA>::push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00752D90: (436, 'generated', 'implicit copy constructor; implicit memberwise copy; field/array copies'),
    0x00773550: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007758D0: (48, 'library', 'operator==; bitset word/mask operations'),
    0x00775900: (48, 'library', 'test; bitset word/mask operations'),
    0x00775930: (48, 'library', 'test; bitset word/mask operations'),
    0x00776360: (98, 'library', 'fill; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007763D0: (101, 'library', 'copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00776440: (103, 'library', 'copy_backward; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00777110: (63, 'library', 'operator~; bitset word/mask operations'),
    0x00777150: (64, 'library', 'operator&; bitset word/mask operations'),
    0x00777190: (64, 'library', 'operator|; bitset word/mask operations'),
    0x007771D0: (111, 'library', 'sentinel node allocation; container allocation; EH frame and node initialization'),
    0x00777260: (111, 'library', 'sentinel node allocation; container allocation; EH frame and node initialization'),
    0x007773A0: (117, 'library', 'node allocation/construct; container allocation; EH frame and node initialization'),
    0x00777430: (88, 'generated', 'implicit copy constructor; implicit memberwise copy; field/array copies'),
    0x00777530: (58, 'library', 'node constructor; placement/node construction; null guard or link/payload stores'),
    0x00777610: (116, 'library', 'copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00777690: (118, 'library', 'copy_backward; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00777710: (23, 'library', 'placement-copy helper; placement/node construction; null guard or link/payload stores'),
    0x00777730: (104, 'library', 'uninitialized_copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007777B0: (104, 'library', 'uninitialized_copy; calls 0x005FF6F0'),
    0x00777830: (107, 'library', 'uninitialized_copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00778FD0: (380, 'library', 'red-black insertion; calls MSVCP71 STL import'),
    0x00779150: (109, 'library', 'allocate/construct node; container allocation; EH frame and node initialization'),
    0x007791E0: (176, 'library', 'erase(iterator,iterator); tree template; parent/left/right links and nil-sentinel tests'),
    0x007798A0: (108, 'library', 'fill; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00779910: (104, 'library', 'uninitialized_fill_n; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00779990: (23, 'library', 'placement-copy helper; placement/node construction; null guard or link/payload stores'),
    0x007799B0: (107, 'library', 'uninitialized_copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00779A30: (104, 'library', 'uninitialized source-list copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00779B70: (181, 'library', 'unique-key insert search; tree template; parent/left/right links and nil-sentinel tests'),
    0x00779F30: (29, 'library', 'construction-range wrapper; calls 0x00777730'),
    0x00779F50: (29, 'library', 'construction-range wrapper; calls 0x007777B0'),
    0x00779F70: (27, 'library', 'construction-range wrapper; calls 0x00777830'),
    0x00779F90: (104, 'library', 'uninitialized_fill_n; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0077A010: (28, 'library', 'list-copy wrapper; calls 0x00779A30'),
    0x0077A340: (47, 'library', 'allocation-fill wrapper; calls 0x00779910'),
    0x0077A660: (27, 'library', 'construction-range wrapper; calls 0x007799B0'),
    0x0077A680: (97, 'library', 'copy constructor; calls 0x0077A010'),
    0x0077AD60: (141, 'library', 'copy constructor; calls 0x004EA840'),
    0x0077AE00: (173, 'library', 'resize; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0077AEB0: (111, 'library', 'insert(iterator,value); container/algorithm; element loads/stores and bounded pointer loop'),
    0x0077AF20: (51, 'library', 'allocation-fill wrapper; calls 0x00779F90'),
    0x0077B250: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0077C1F0: (131, 'library', 'push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0077C280: (38, 'library', 'operator=; container assignment; self check, range assignment, return self'),
    0x0077C2B0: (115, 'library', 'insert(iterator,value); container/algorithm; element loads/stores and bounded pointer loop'),
    0x007800F0: (131, 'library', 'push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00793AF0: (30, 'library', 'std::bitset<16>::count; bitset word/mask operations'),
    0x00794CA0: (34, 'generated', 'scalar deleting destructor for IStream/OStream; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00794ED0: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00794F10: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00794F50: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00794F90: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00794FD0: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795010: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795050: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795090: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x007950D0: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795110: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795150: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795190: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x007951D0: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795210: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795250: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795290: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x007952D0: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795310: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795350: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795390: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x007953D0: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795410: (57, 'generated', 'descriptor cast; cast template; null check, descriptor/base walk, self-or-null return'),
    0x00795450: (44, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007A0D50: (72, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; calls MSVCP71 STL import'),
    0x007A0DA0: (55, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; calls MSVCP71 STL import'),
    0x007A1230: (117, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007A12C0: (138, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007A1360: (380, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; calls MSVCP71 STL import'),
    0x007A15E0: (205, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; calls MSVCP71 STL import'),
    0x007A1BC0: (176, 'library', 'std::map<std::string,std::wstring> node/pair/tree helper; tree template; parent/left/right links and nil-sentinel tests'),
    0x007AADD0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007AADE0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007AADF0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007AAE50: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007AAE60: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007AAE70: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007AC300: (24, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007AC400: (111, 'library', 'std::list<BfEditNode*> sentinel allocation/self-links; container allocation; EH frame and node initialization'),
    0x007AC490: (105, 'library', 'std::list<BfEditNode*> node allocation/construct; container allocation; EH frame and node initialization'),
    0x007AC760: (71, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007AC7B0: (43, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007AC990: (5, 'generated', 'getBaseType; descriptor tail jump to 0x00836320'),
    0x007AC9A0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007AC9B0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007AC9C0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007AC9D0: (6, 'generated', 'getInstanceSize; descriptor getInstanceSize; exact load/ret'),
    0x007AD010: (27, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007AE720: (117, 'library', 'std::map<std::string,Font*> value-node allocation; container allocation; EH frame and node initialization'),
    0x007AE7B0: (138, 'library', 'std::map<std::string,Font*> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007AE910: (380, 'library', 'std::_Tree<std::string,Font*> insert/rebalance; map/set<T> too long; calls MSVCP71 STL import'),
    0x007AEA90: (205, 'library', 'std::map<std::string,Font*> unique insert; calls MSVCP71 STL import'),
    0x007AEDF0: (176, 'library', 'std::map<std::string,Font*> erase range; tree template; parent/left/right links and nil-sentinel tests'),
    0x007AF0E0: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007B0310: (107, 'library', 'std::vector<HudPendingRequest> uninitialized copy; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007B0520: (104, 'library', 'std::vector<HudPendingRequest> copy backward; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007B0680: (27, 'library', 'std::vector<HudPendingRequest> construction wrapper; calls 0x007B0310'),
    0x007B0700: (41, 'library', 'std::vector<HudPendingRequest> backward-copy wrapper; calls 0x007B0520'),
    0x007B0A80: (103, 'library', 'std::vector<HudPendingRequest> erase range; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007B0C00: (129, 'library', 'std::vector<HudPendingRequest> push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007B4120: (87, 'library', 'std::_Tree<uint64_t,HudAwardDescription> rotation; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B4180: (81, 'library', 'std::_Tree<uint64_t,HudAwardDescription> iterator decrement; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B41E0: (75, 'library', 'std::_Tree<uint64_t,HudAwardDescription> iterator increment; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B4230: (69, 'library', 'std::map<uint64_t,HudAwardDescription> lower_bound, unsigned high/low key compare; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B4280: (83, 'library', 'std::_Tree<uint64_t,HudAwardDescription> left rotation; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B42E0: (99, 'library', 'std::pair<const uint64_t,HudAwardDescription> copy constructor; calls MSVCP71 STL import'),
    0x007B4350: (138, 'library', 'std::_Tree<uint64_t,HudAwardDescription> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007B43F0: (117, 'library', 'std::_Tree<uint64_t,HudAwardDescription> value-node allocation; container allocation; EH frame and node initialization'),
    0x007B4480: (380, 'library', 'std::_Tree<uint64_t,HudAwardDescription> insertion/rebalance; calls MSVCP71 STL import'),
    0x007B4670: (204, 'library', 'std::map<uint64_t,HudAwardDescription> unique insert; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B4740: (408, 'library', 'std::map<uint64_t,HudAwardDescription> hint insert; tree template; parent/left/right links and nil-sentinel tests'),
    0x007B48E0: (249, 'library', 'std::map<uint64_t,HudAwardDescription>::operator[]; calls MSVCP71 STL import'),
    0x007BF960: (117, 'library', 'std::_Tree<std::string,PlayerProfile*> value-node allocation; container allocation; EH frame and node initialization'),
    0x007BF9F0: (138, 'library', 'std::_Tree<std::string,PlayerProfile*> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007BFA90: (380, 'library', 'std::_Tree<std::string,PlayerProfile*> insertion/rebalance; calls MSVCP71 STL import'),
    0x007BFCE0: (205, 'library', 'std::map<std::string,PlayerProfile*> unique insert; calls MSVCP71 STL import'),
    0x007BFE80: (176, 'library', 'std::map<std::string,PlayerProfile*> erase range; tree template; parent/left/right links and nil-sentinel tests'),
    0x007C0010: (117, 'library', 'std::_Tree<std::string,CharacterProfile*> value-node allocation; container allocation; EH frame and node initialization'),
    0x007C00A0: (138, 'library', 'std::_Tree<std::string,CharacterProfile*> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007C0140: (380, 'library', 'std::_Tree<std::string,CharacterProfile*> insertion/rebalance; calls MSVCP71 STL import'),
    0x007C0370: (205, 'library', 'std::map<std::string,CharacterProfile*> unique insert; calls MSVCP71 STL import'),
    0x007C0690: (117, 'library', 'std::_Tree<std::string,ModSetting*> value-node allocation; container allocation; EH frame and node initialization'),
    0x007C0720: (138, 'library', 'std::_Tree<std::string,ModSetting*> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007C07C0: (138, 'library', 'std::_Tree<std::string,std::map<int,int>> sentinel allocation; container allocation; EH frame and node initialization'),
    0x007C0860: (380, 'library', 'std::_Tree<std::string,ModSetting*> insertion/rebalance; calls MSVCP71 STL import'),
    0x007C0BA0: (205, 'library', 'std::map<std::string,ModSetting*> unique insert; calls MSVCP71 STL import'),
    0x007C0C70: (120, 'library', 'std::map<int,int> copy construction; tree template; EH-protected sentinel self-links and copy'),
    0x007C0D00: (71, 'library', 'std::_Tree<std::string,std::map<int,int>> value-node construction; calls MSVCP71 STL import'),
    0x007C0DA0: (117, 'library', 'std::_Tree<std::string,std::map<int,int>> value-node allocation; container allocation; EH frame and node initialization'),
    0x007C0FB0: (205, 'library', 'std::map<std::string,std::map<int,int>> unique insert; calls MSVCP71 STL import'),
    0x007C1440: (6, 'generated', 'getInstanceSize; descriptor getInstanceSize; exact load/ret'),
    0x007C14B0: (114, 'generated', 'implicit copy constructor; implicit memberwise copy; field/array copies'),
    0x007C1530: (67, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C1580: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C1590: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C15A0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C15B0: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C1D50: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C2000: (5, 'generated', 'getBaseType; descriptor tail jump to 0x0082d250'),
    0x007C2010: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C2020: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C2030: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C2080: (74, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C23A0: (5, 'generated', 'getBaseType; descriptor tail jump to 0x00835700'),
    0x007C23B0: (45, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C23E0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C23F0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C2400: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C2410: (39, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C24A0: (5, 'generated', 'getBaseType; descriptor tail jump to 0x007d3b70'),
    0x007C24B0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C24C0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C24D0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C2520: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C2560: (86, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C2630: (5, 'generated', 'getBaseType; descriptor tail jump to 0x007c1b20'),
    0x007C2640: (42, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C2670: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C2680: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C2690: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C26A0: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C31D0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C31E0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C31F0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C3200: (6, 'generated', 'getInstanceSize; descriptor getInstanceSize; exact load/ret'),
    0x007C3210: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C3220: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C3230: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C3240: (6, 'generated', 'getInstanceSize; descriptor getInstanceSize; exact load/ret'),
    0x007C3250: (47, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C3280: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C3290: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C32A0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C5460: (135, 'library', 'std::vector<ListBoxCell*> erase range using memmove; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007C5680: (52, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C57C0: (27, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x007C5C30: (80, 'library', 'std::vector<ListBoxCell*> push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007C8060: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C8A70: (27, 'generated', 'ClassTypeDescriptor<BfListBoxData>::create; descriptor factory; allocation/null branch and construction'),
    0x007C8B10: (8, 'generated', 'ClassTypeDescriptor<BfOccupiedVehicleData>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007C8B20: (8, 'generated', 'ClassTypeDescriptor<BfOccupiedVehicleData>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007C8B30: (6, 'generated', 'ClassTypeDescriptor<BfOccupiedVehicleData>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007C8F90: (43, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007C8FC0: (27, 'generated', 'ClassTypeDescriptor<BfOccupiedVehicleData>::create; descriptor factory; allocation/null branch and construction'),
    0x007CA8A0: (39, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CA8D0: (50, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CA910: (50, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CAD80: (8, 'generated', 'ClassTypeDescriptor<VariableColorEffect>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CAD90: (8, 'generated', 'ClassTypeDescriptor<VariableColorEffect>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CADA0: (6, 'generated', 'ClassTypeDescriptor<VariableColorEffect>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CADF0: (38, 'generated', 'ClassTypeDescriptor<VariableColorEffect>::create; descriptor factory; allocation/null branch and construction'),
    0x007CB330: (49, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CB5A0: (5, 'generated', 'ClassTypeDescriptor<Bf2MoveEffect>::getBaseType; descriptor tail jump to 0x00832700'),
    0x007CB5B0: (8, 'generated', 'ClassTypeDescriptor<Bf2MoveEffect>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CB5C0: (8, 'generated', 'ClassTypeDescriptor<Bf2MoveEffect>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CB5D0: (6, 'generated', 'ClassTypeDescriptor<Bf2MoveEffect>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CB6C0: (32, 'generated', 'ClassTypeDescriptor<Bf2MoveEffect>::create; descriptor factory; allocation/null branch and construction'),
    0x007CB700: (5, 'generated', 'ClassTypeDescriptor<Bf2BlendFuncEffect>::getBaseType; descriptor tail jump to 0x008396e0'),
    0x007CB710: (8, 'generated', 'ClassTypeDescriptor<Bf2BlendFuncEffect>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CB720: (8, 'generated', 'ClassTypeDescriptor<Bf2BlendFuncEffect>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CB730: (6, 'generated', 'ClassTypeDescriptor<Bf2BlendFuncEffect>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CB7A0: (38, 'generated', 'ClassTypeDescriptor<Bf2BlendFuncEffect>::create; descriptor factory; allocation/null branch and construction'),
    0x007CB870: (5, 'generated', 'ClassTypeDescriptor<Bf2ActionListAction>::getBaseType; descriptor tail jump to 0x00834d30'),
    0x007CB880: (8, 'generated', 'ClassTypeDescriptor<Bf2ActionListAction>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CB890: (8, 'generated', 'ClassTypeDescriptor<Bf2ActionListAction>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CB8A0: (6, 'generated', 'ClassTypeDescriptor<Bf2ActionListAction>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CB930: (33, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CB960: (38, 'generated', 'ClassTypeDescriptor<Bf2ActionListAction>::create; descriptor factory; allocation/null branch and construction'),
    0x007CB9B0: (8, 'generated', 'ClassTypeDescriptor<Bf2TileNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CB9C0: (8, 'generated', 'ClassTypeDescriptor<Bf2TileNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CB9D0: (6, 'generated', 'ClassTypeDescriptor<Bf2TileNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CBA20: (49, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CBB80: (72, 'generated', 'ClassTypeDescriptor<Bf2TileNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007CBE00: (39, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CC5C0: (96, 'generated', 'VC7.1 node allocation/construction; list node template; copy links and payload; ret12'),
    0x007CC660: (111, 'generated', 'VC7.1 node allocation/construction; list node template; allocate, construct links/payload, EH frame'),
    0x007CC6F0: (111, 'generated', 'VC7.1 node allocation/construction; list node template; allocate, construct links/payload, EH frame'),
    0x007CC780: (111, 'generated', 'VC7.1 node allocation/construction; list node template; allocate, construct links/payload, EH frame'),
    0x007CC810: (109, 'generated', 'VC7.1 node allocation/construction; list node template; allocate, construct links/payload, EH frame'),
    0x007CC8A0: (109, 'generated', 'VC7.1 node allocation/construction; list node template; allocate, construct links/payload, EH frame'),
    0x007CC9A0: (105, 'generated', 'VC7.1 node allocation/construction; list node template; allocate, construct links/payload, EH frame'),
    0x007CD400: (33, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CDB50: (5, 'generated', 'ClassTypeDescriptor<Bf2FixedSliderNode>::getBaseType; descriptor tail jump to 0x007d4850'),
    0x007CDB60: (8, 'generated', 'ClassTypeDescriptor<Bf2FixedSliderNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CDB70: (8, 'generated', 'ClassTypeDescriptor<Bf2FixedSliderNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CDB80: (6, 'generated', 'ClassTypeDescriptor<Bf2FixedSliderNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CDC80: (78, 'generated', 'ClassTypeDescriptor<Bf2FixedSliderNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007CDE70: (5, 'generated', 'ClassTypeDescriptor<Bf2NewListBoxNode>::getBaseType; descriptor tail jump to 0x007c3320'),
    0x007CDE80: (8, 'generated', 'ClassTypeDescriptor<Bf2NewListBoxNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CDE90: (8, 'generated', 'ClassTypeDescriptor<Bf2NewListBoxNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CDEA0: (6, 'generated', 'ClassTypeDescriptor<Bf2NewListBoxNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CDEF0: (52, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CDF30: (71, 'generated', 'ClassTypeDescriptor<Bf2NewListBoxNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007CE260: (49, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CE900: (5, 'generated', 'ClassTypeDescriptor<Bf2MiniMenuMapNode>::getBaseType; descriptor tail jump to 0x007764b0'),
    0x007CE910: (8, 'generated', 'ClassTypeDescriptor<Bf2MiniMenuMapNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CE920: (8, 'generated', 'ClassTypeDescriptor<Bf2MiniMenuMapNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CE930: (6, 'generated', 'ClassTypeDescriptor<Bf2MiniMenuMapNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CE940: (46, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007CFED0: (40, 'generated', 'ClassTypeDescriptor<Bf2MiniMenuMapNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007CFF00: (5, 'generated', 'ClassTypeDescriptor<Bf2CallFunctionAction>::getBaseType; descriptor tail jump to 0x00834a50'),
    0x007CFF10: (8, 'generated', 'ClassTypeDescriptor<Bf2CallFunctionAction>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007CFF20: (8, 'generated', 'ClassTypeDescriptor<Bf2CallFunctionAction>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007CFF30: (6, 'generated', 'ClassTypeDescriptor<Bf2CallFunctionAction>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007CFFB0: (38, 'generated', 'ClassTypeDescriptor<Bf2CallFunctionAction>::create; descriptor factory; allocation/null branch and construction'),
    0x007D0120: (49, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D01C0: (5, 'generated', 'ClassTypeDescriptor<Bf2CompassNode>::getBaseType; descriptor tail jump to 0x007d1800'),
    0x007D01D0: (36, 'generated', 'ClassTypeDescriptor<Bf2CompassNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D0200: (8, 'generated', 'ClassTypeDescriptor<Bf2CompassNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D0210: (8, 'generated', 'ClassTypeDescriptor<Bf2CompassNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D0220: (6, 'generated', 'ClassTypeDescriptor<Bf2CompassNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D0A30: (5, 'generated', 'ClassTypeDescriptor<Bf2ButtonNode>::getBaseType; descriptor tail jump to 0x007acef0'),
    0x007D0A40: (8, 'generated', 'ClassTypeDescriptor<Bf2ButtonNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D0A50: (8, 'generated', 'ClassTypeDescriptor<Bf2ButtonNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D0A60: (6, 'generated', 'ClassTypeDescriptor<Bf2ButtonNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D0C70: (49, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D0CB0: (38, 'generated', 'ClassTypeDescriptor<Bf2ButtonNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D0EA0: (5, 'generated', 'ClassTypeDescriptor<Bf2EditNode>::getBaseType; descriptor tail jump to 0x007ac340'),
    0x007D0EB0: (8, 'generated', 'ClassTypeDescriptor<Bf2EditNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D0EC0: (8, 'generated', 'ClassTypeDescriptor<Bf2EditNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D0ED0: (6, 'generated', 'ClassTypeDescriptor<Bf2EditNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D0F70: (65, 'generated', 'ClassTypeDescriptor<Bf2EditNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D0FC0: (49, 'generated', 'MSVC scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D13C0: (32, 'generated', 'ClassTypeDescriptor<Bf2BarNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D13E0: (8, 'generated', 'ClassTypeDescriptor<Bf2BarNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D13F0: (8, 'generated', 'ClassTypeDescriptor<Bf2BarNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D1400: (6, 'generated', 'ClassTypeDescriptor<Bf2BarNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D1880: (8, 'generated', 'ClassTypeDescriptor<Bf2TransformListNode>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D1890: (8, 'generated', 'ClassTypeDescriptor<Bf2TransformListNode>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D18A0: (6, 'generated', 'ClassTypeDescriptor<Bf2TransformListNode>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D1C00: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D1CB0: (33, 'generated', 'ClassTypeDescriptor<Bf2TransformListNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D1D10: (42, 'generated', 'ClassTypeDescriptor<Bf2RightAlignedStyle>::create; descriptor factory; allocation/null branch and construction'),
    0x007D1D40: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D1D50: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D1D60: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D1D70: (34, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D2B90: (66, 'generated', 'ClassTypeDescriptor<BfButtonNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D2BE0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D2BF0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D2C00: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D2C10: (24, 'generated', 'ClassTypeDescriptor<BfNavigationButtonNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D2C30: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D2C40: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D2C50: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D2C60: (24, 'generated', 'ClassTypeDescriptor<BfSelectButtonNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D2C80: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D2C90: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D2CA0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D33D0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D33E0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D33F0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D3400: (86, 'generated', 'ClassTypeDescriptor<BfTransformNodeSize>::create; descriptor factory; allocation/null branch and construction'),
    0x007D34E0: (86, 'generated', 'ClassTypeDescriptor<BfTransformNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D36A0: (52, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D3720: (52, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D3A90: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D3AA0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D3AB0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D3B10: (54, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D3B50: (24, 'generated', 'ClassTypeDescriptor<BfTextNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D3EA0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D3EB0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D3EC0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D3ED0: (5, 'generated', 'getBaseType tail thunk; descriptor tail jump to 0x00833ab0'),
    0x007D3EE0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D3EF0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D3F00: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D4470: (81, 'generated', 'ClassTypeDescriptor<BfFixedSliderNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D4B80: (78, 'generated', 'ClassTypeDescriptor<BfSliderNode>::create; descriptor factory; allocation/null branch and construction'),
    0x007D4D10: (5, 'generated', 'getBaseType tail thunk; descriptor tail jump to 0x008298a0'),
    0x007D4D20: (62, 'generated', 'ClassTypeDescriptor<LocaleStringData>::create; descriptor factory; allocation/null branch and construction'),
    0x007D4D60: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x007D4D70: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x007D4D80: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x007D4D90: (50, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x007D5830: (118, 'library', 'std::istrstream constructor; calls MSVCP71 STL import'),
    0x007D5A30: (117, 'library', 'std::_Tree node allocation; container allocation; EH frame and node initialization'),
    0x007D5BA0: (380, 'library', 'std::_Tree::_Insert; calls MSVCP71 STL import'),
    0x007D5DA0: (184, 'library', 'std::map<unsigned short,DifGlyph*>::insert; tree template; parent/left/right links and nil-sentinel tests'),
    0x007D5E60: (181, 'library', 'std::map<unsigned int,float>::insert; tree template; parent/left/right links and nil-sentinel tests'),
    0x007D5F20: (353, 'library', 'std::map<unsigned short,DifGlyph*>::insert hint; tree template; parent/left/right links and nil-sentinel tests'),
    0x007D6090: (176, 'library', 'std::_Tree::erase range; tree template; parent/left/right links and nil-sentinel tests'),
    0x007D6190: (118, 'library', 'std::map<unsigned short,DifGlyph*>::operator[]; tree template; parent/left/right links and nil-sentinel tests'),
    0x007D6870: (176, 'library', 'std::_Tree::erase range; tree template; parent/left/right links and nil-sentinel tests'),
    0x007DFA90: (82, 'library', 'std::vector<ISound*>::push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007DFAF0: (72, 'library', 'std::vector<ISound*>::insert; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007DFE10: (38, 'library', 'std::uninitialized_copy<ISound*>; trivial-element uninitialized copy; byte-span memmove and end return'),
    0x007E0850: (106, 'library', 'std::uninitialized_copy<ISound*>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007F2A4E: (94, 'library', 'std::vector<8-byte record>::push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007F2B06: (72, 'library', 'std::vector<8-byte record>::insert; container/algorithm; element loads/stores and bounded pointer loop'),
    0x007F2DC5: (82, 'library', 'std::uninitialized_copy<8-byte record>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0080115B: (118, 'generated', 'checkPointer<T> specialization; pointer guard template; null-only diagnostic stream; return self'),
    0x0080CFE0: (123, 'generated', 'checkPointer<T> specialization; pointer guard template; null-only diagnostic stream; return self'),
    0x00813C20: (31, 'library', 'std::fill<4-byte value>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081F4A0: (56, 'library', 'std::copy<20-byte record>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081F4E0: (57, 'library', 'std::copy_backward<20-byte record>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081F5B0: (53, 'library', 'std::fill<20-byte record>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081F5F0: (45, 'library', 'std::_Construct<20-byte record>; placement/node construction; null guard or link/payload stores'),
    0x0081F620: (107, 'library', 'std::uninitialized_copy<20-byte record>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081F6A0: (104, 'library', 'std::uninitialized_fill_n<20-byte record>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081F720: (27, 'library', 'std::vector<20-byte record>::_Ucopy; calls 0x0081F620'),
    0x0081F740: (41, 'library', 'std::vector<20-byte record>::_Ufill; calls 0x0081F6A0'),
    0x0081FA20: (167, 'library', 'std::vector<20-byte record>::resize; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081FAD0: (105, 'library', 'std::vector<20-byte record>::insert; container/algorithm; element loads/stores and bounded pointer loop'),
    0x0081FB60: (131, 'library', 'std::vector<20-byte record>::push_back; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00826F50: (82, 'library', 'std::_Tree::_Rrotate; tree template; parent/left/right links and nil-sentinel tests'),
    0x00826FB0: (45, 'library', 'std::_Tree node constructor; placement/node construction; null guard or link/payload stores'),
    0x00826FE0: (78, 'library', 'std::_Tree::_Lrotate; tree template; parent/left/right links and nil-sentinel tests'),
    0x00827070: (19, 'library', 'std::_Construct<4-byte value>; placement/node construction; null guard or link/payload stores'),
    0x008270F0: (117, 'library', 'std::_Tree node allocation; container allocation; EH frame and node initialization'),
    0x00827180: (138, 'library', 'std::_Tree sentinel allocation; container allocation; EH frame and node initialization'),
    0x00827220: (104, 'library', 'std::uninitialized_copy<4-byte value>; container/algorithm; element loads/stores and bounded pointer loop'),
    0x00827A50: (185, 'library', 'std::set<unsigned int>::insert; tree template; parent/left/right links and nil-sentinel tests'),
    0x00827D40: (29, 'library', 'std::vector<4-byte value>::_Ucopy; calls 0x00827220'),
    0x00827DB0: (185, 'library', 'std::vector<4-byte value> copy constructor; calls 0x004F75F0'),
    0x00829110: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00829120: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00829130: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00829160: (39, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829190: (43, 'generated', 'ClassTypeDescriptor<Pointer>::create; descriptor factory; allocation/null branch and construction'),
    0x00829600: (50, 'generated', 'ClassTypeDescriptor<StringData>::create; descriptor factory; allocation/null branch and construction'),
    0x00829640: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00829650: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00829660: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00829670: (52, 'generated', 'ClassTypeDescriptor<StringRefData>::create; descriptor factory; allocation/null branch and construction'),
    0x008296B0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008296C0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x008296D0: (6, 'generated', 'ClassTypeDescriptor<StringRefData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x008296E0: (52, 'generated', 'ClassTypeDescriptor<WstringRefData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x00829720: (8, 'generated', 'ClassTypeDescriptor<WstringRefData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00829730: (8, 'generated', 'ClassTypeDescriptor<WstringRefData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00829740: (6, 'generated', 'ClassTypeDescriptor<WstringRefData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00829750: (50, 'generated', 'ClassTypeDescriptor<WstringData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x00829790: (8, 'generated', 'ClassTypeDescriptor<WstringData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008297A0: (8, 'generated', 'ClassTypeDescriptor<WstringData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x008297B0: (6, 'generated', 'ClassTypeDescriptor<WstringData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x008297C0: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829800: (39, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829830: (39, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829860: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829BE0: (8, 'generated', 'ClassTypeDescriptor<Data,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00829BF0: (8, 'generated', 'ClassTypeDescriptor<Data,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00829C00: (6, 'generated', 'ClassTypeDescriptor<Data,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00829C10: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829D00: (47, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829D70: (74, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00829E00: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082A560: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082A590: (39, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082AC90: (8, 'generated', 'ClassTypeDescriptor<Object,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082ACA0: (8, 'generated', 'ClassTypeDescriptor<Object,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082ACB0: (6, 'generated', 'ClassTypeDescriptor<Object,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082ACC0: (24, 'generated', 'ClassTypeDescriptor<Object,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082B4D0: (5, 'generated', 'ClassTypeDescriptor<MovePointer,Base>::getBaseType; descriptor tail jump to 0x008291c0'),
    0x0082B4E0: (76, 'generated', 'ClassTypeDescriptor<MovePointer,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082B530: (8, 'generated', 'ClassTypeDescriptor<MovePointer,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082B540: (8, 'generated', 'ClassTypeDescriptor<MovePointer,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082B550: (6, 'generated', 'ClassTypeDescriptor<MovePointer,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082B8D0: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082D7E0: (8, 'generated', 'ClassTypeDescriptor<Effect,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082D7F0: (8, 'generated', 'ClassTypeDescriptor<Effect,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082D800: (6, 'generated', 'ClassTypeDescriptor<Effect,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082D8A0: (24, 'generated', 'ClassTypeDescriptor<Effect,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082DB60: (61, 'generated', 'ClassTypeDescriptor<IntData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082DBA0: (8, 'generated', 'ClassTypeDescriptor<IntData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082DBB0: (8, 'generated', 'ClassTypeDescriptor<IntData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082DBC0: (6, 'generated', 'ClassTypeDescriptor<IntData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082DBD0: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082DC10: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082DF00: (48, 'generated', 'ClassTypeDescriptor<BoolData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082DF30: (8, 'generated', 'ClassTypeDescriptor<BoolData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082DF40: (8, 'generated', 'ClassTypeDescriptor<BoolData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082DF50: (6, 'generated', 'ClassTypeDescriptor<BoolData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082E200: (61, 'generated', 'ClassTypeDescriptor<FloatData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082E240: (5, 'generated', 'ClassTypeDescriptor<Pointer,Base>::getDescription; descriptor tail jump to 0x0080d430'),
    0x0082E250: (8, 'generated', 'ClassTypeDescriptor<FloatData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082E260: (8, 'generated', 'ClassTypeDescriptor<FloatData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082E270: (6, 'generated', 'ClassTypeDescriptor<FloatData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082E280: (5, 'generated', 'ClassTypeDescriptor<StringData,Base>::getBaseType; descriptor tail jump to 0x00829c50'),
    0x0082E290: (59, 'generated', 'ClassTypeDescriptor<FloatRefData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082E2D0: (8, 'generated', 'ClassTypeDescriptor<FloatRefData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082E2E0: (8, 'generated', 'ClassTypeDescriptor<FloatRefData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082E2F0: (6, 'generated', 'ClassTypeDescriptor<FloatRefData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082E300: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082E340: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082E490: (5, 'generated', 'ClassTypeDescriptor<Pointer,Base>::getBaseType; descriptor tail jump to 0x0082ace0'),
    0x0082E4A0: (8, 'generated', 'ClassTypeDescriptor<Function,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082E4B0: (8, 'generated', 'ClassTypeDescriptor<Function,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082E4C0: (6, 'generated', 'ClassTypeDescriptor<Function,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082E4D0: (49, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082E570: (41, 'generated', 'ClassTypeDescriptor<Function,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082E9D0: (54, 'generated', 'ClassTypeDescriptor<LogicalData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082EA10: (8, 'generated', 'ClassTypeDescriptor<LogicalData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082EA20: (8, 'generated', 'ClassTypeDescriptor<LogicalData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082EA30: (6, 'generated', 'ClassTypeDescriptor<LogicalData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082EA40: (54, 'generated', 'ClassTypeDescriptor<EqualData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082EA80: (8, 'generated', 'ClassTypeDescriptor<EqualData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082EA90: (8, 'generated', 'ClassTypeDescriptor<EqualData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082EAA0: (6, 'generated', 'ClassTypeDescriptor<EqualData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082EC00: (54, 'generated', 'ClassTypeDescriptor<OrData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082EC40: (8, 'generated', 'ClassTypeDescriptor<OrData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082EC50: (8, 'generated', 'ClassTypeDescriptor<OrData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082EC60: (6, 'generated', 'ClassTypeDescriptor<OrData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082EC70: (54, 'generated', 'ClassTypeDescriptor<AndData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082ECB0: (8, 'generated', 'ClassTypeDescriptor<AndData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082ECC0: (8, 'generated', 'ClassTypeDescriptor<AndData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082ECD0: (6, 'generated', 'ClassTypeDescriptor<AndData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082ED50: (54, 'generated', 'ClassTypeDescriptor<NotData,Base>::create; descriptor factory; allocation/null branch and construction'),
    0x0082ED90: (8, 'generated', 'ClassTypeDescriptor<NotData,Base>::addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0082EDA0: (8, 'generated', 'ClassTypeDescriptor<NotData,Base>::removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0082EDB0: (6, 'generated', 'ClassTypeDescriptor<NotData,Base>::getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0082F5F0: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0082FF60: (5, 'generated', 'getBaseType; descriptor tail jump to 0x0082d860'),
    0x00831AB0: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00831DF0: (5, 'generated', 'getBaseType; descriptor tail jump to 0x0083c320'),
    0x00832550: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00832560: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00832570: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00832740: (32, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00832D60: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00832D70: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00832D80: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00832E20: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00832E30: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00832E40: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00832E50: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00832E60: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00832E70: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00833170: (32, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00833190: (39, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x008331C0: (42, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x008337A0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008337B0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x008337C0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00833A60: (75, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x008342C0: (6, 'generated', 'getInstanceSize; descriptor getInstanceSize; exact load/ret'),
    0x008342D0: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x008349E0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008349F0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00834A00: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00834A10: (6, 'generated', 'getInstanceSize; descriptor getInstanceSize; exact load/ret'),
    0x00834AE0: (31, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00834D00: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00834D10: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00834D20: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00834D90: (43, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00834DC0: (45, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00835460: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00835470: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00835480: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00835660: (33, 'generated', 'scalar deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x008356D0: (41, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00835CC0: (61, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00835D10: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00835D20: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00835D30: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00835D40: (33, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00836CE0: (39, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00837660: (49, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00837940: (78, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00837990: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008379A0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x008379B0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x008383A0: (5, 'generated', 'getBaseType; descriptor tail jump to 0x0082b9e0'),
    0x008383B0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008383C0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x008383D0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00838420: (24, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x008387D0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x008387E0: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x008387F0: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00838830: (49, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x00838D40: (42, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x00838F20: (20, 'generated', 'copy assignment; implicit memberwise copy; field/array copies'),
    0x00839640: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x00839650: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x00839660: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x00839720: (38, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x0083A130: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0083A140: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0083A150: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0083A1C0: (27, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x0083AD80: (33, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083B050: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0083B060: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0083B070: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0083B0C0: (28, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x0083B2D0: (67, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083B400: (39, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083BEE0: (53, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083BF80: (33, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083C1D0: (5, 'generated', 'getBaseType; descriptor tail jump to 0x0083a160'),
    0x0083C1E0: (59, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x0083C220: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0083C230: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0083C240: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0083C260: (68, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083C2F0: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0083C300: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0083C310: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0083C360: (24, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
    0x0083C890: (34, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083CB50: (8, 'generated', 'addInstance; descriptor addInstance; static counter +/-1/ret'),
    0x0083CB60: (8, 'generated', 'removeInstance; descriptor removeInstance; static counter +/-1/ret'),
    0x0083CB70: (6, 'generated', 'getInstanceCount; descriptor getInstanceCount; exact load/ret'),
    0x0083CB80: (49, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083CC40: (39, 'generated', 'scalar-deleting destructor; flag-bit0 deletion wrapper; conditional free; return self/ret4'),
    0x0083CFF0: (32, 'generated', 'create; descriptor factory; allocation/null branch and construction'),
}
# Individually identified GameSpy SDK routines; upstream source establishes vendor
# provenance. This table makes no source-equivalence or engine-recovery claim.
REVIEWED_GAMESPY_BODIES = {
    0x00672CB0: (149, 'gpiProfileListAdd; Nonpositive id ->null; lookup existing; zero profile record and TableEnter; increment profile count; lookup inserted id.'),
    0x00672D50: (250, 'gpiDeleteProfile; Delete operation; delprofile/sesskey/id/final tokens; remove own profile; deleting state5; blocking process/operation cleanup/disconnect.'),
    0x00672E50: (89, 'gpiFindProfileByUser; Build nick/email/output/found record; map with672AF0 predicate; absent match writes null.'),
    0x00673560: (148, 'gpiLoadDiskProfiles; gp.info opened rt, fscanf version2, repeated readDiskProfile, fclose and clear file.'),
    0x00673600: (173, 'gpiIsValidDate; Blank0/0/0; negative rejection; month/day switch, leap-year modulo4/100/400,1900..2079 and June6 cutoff.'),
    0x006736D0: (80, 'gpiIntToDate; Validate packed date; invalid date error; extract day>>24,month>>16&255,year low16.'),
    0x00673720: (532, 'gpiInfoCacheToArg; Profile cache to GPGetInfoResponseArg: bounded strings31/21/51/76/11/3/128 and scalar/date fields.'),
    0x006739F0: (47, 'gpiSendLocalInfo; Append info then value to updatepro buffer, return first failure; ECX/EDX and buffer offset in original instructions distinguish local versus user.'),
    0x00673A20: (47, 'gpiSendUserInfo; Append info then value to updateui buffer, return first failure; inspected buffer offset differs from6739F0.'),
    0x006747B0: (198, 'gpiSetInfod; Only birthday selector0x70A; date validation, day/month/year packing, decimal formatting and birthday token.'),
    0x00674880: (127, 'gpiSendGetInfo; getprofile/sesskey/profileid/id/final serialization through buffer append helpers.'),
    0x00674900: (322, 'gpiGetInfo; Cache enabled/usecache/cache-present path constructs result and queues callback; otherwise add operation/send request; optional blocking process.'),
    0x00674A50: (151, 'gpiFreeInfoCache; Free seven owned strings then cache, null each; cache absent returns.'),
    0x00674AF0: (190, 'gpiSetInfoCache; Cache-disabled true; otherwise release old, allocate/copy240-byte cache, strdup seven strings; allocation result Boolean.'),
    0x00675290: (105, 'gpiAppendCharToBuffer; Grow full buffer by0x4000; byte append and NUL; update pointer,size,length; OOM error.'),
    0x00675300: (171, 'gpiAppendStringToBufferLen; Null input returns0; grow by max(0x4000,len),copy len and NUL; update buffer triple.'),
    0x006753B0: (39, 'gpiAppendStringToBuffer; strlen then appendStringToBufferLen675300.'),
    0x006753E0: (87, 'gpiAppendIntToBuffer; sprintf signed decimal into16-byte scratch then appendStringToBufferLen.'),
    0x006754E0: (112, 'gpiSendOrBufferChar; Empty peer output and message array attempt direct send; unsent byte appends675290.'),
    0x00675550: (180, 'gpiSendOrBufferStringLen; Direct-send loop when empty peer queues; buffer remaining suffix; zero length shortcut.'),
    0x00675610: (39, 'gpiSendOrBufferString; strlen then sendOrBufferStringLen675550.'),
    0x00675640: (87, 'gpiSendOrBufferInt; Signed decimal16-byte scratch then675550.'),
    0x006756A0: (87, 'gpiSendOrBufferUInt; Unsigned decimal16-byte scratch then675550.'),
    0x00675820: (209, 'gpiSendFromBuffer; Send remaining bytes until blocked/error; optional prefix compaction memmove; preserve position otherwise; optional closed output.'),
    0x00675900: (284, 'gpiReadMessageFromBuffer; Find newline preceded by msg token; parse m/len, wait for full NUL-terminated payload; advance pos or parse error3.'),
    0x00675A20: (64, 'gpiClipBufferToPosition; Null guards; subtract pos,memmove remainder,NUL,clear pos.'),
    0x00675A60: (205, 'gpiSendServerBuddyMessage; Bounded message copy; bm/type,sesskey,to,msg/final wire tokens.'),
    0x00675B30: (203, 'gpiSendBuddyMessage; Connected peer or profile buddy IP/port; create/start peer or server fallback, special0xB00 failure; enqueue peer message.'),
    0x00675C00: (31, 'gpiFixBuddyIndices; Profile buddy status index greater than removed index decrements; returns true.'),
    0x00676570: (483, 'gpiProcessPeerAcceptingConnection; auth/pid/nick/sig/final protocol; MD5 of password/user/profile; aack/anack and connected/disconnected state.'),
    0x00676760: (129, 'gpiPeerSendMessages; Only no partial output; first queued message send; delete fully sent records until blocked; close on errors.'),
    0x006767F0: (548, 'gpiProcessPeerConnected; Flush output,read buffer,refresh300-second expiry; buddy message/UTM callbacks,ping/pong and transfer200..208 dispatch.'),
    0x00676B00: (85, 'gpiDestroyPeer; Transfer notification; shutdown/close socket; free input/output, message array and peer.'),
    0x00676B60: (220, 'gpiRemovePeer; Unlink list; server fallback for message types<100; then peer transfer/socket/buffer cleanup.'),
    0x00676C50: (110, 'gpiSetPeerSocketSizes (older SDK helper); Original accepting/connect paths call676C50 after creating a socket. Instructions try receive sizes16K,32K,64K,128K,256K via660B60;send sizes16K,32K,64K via660B90;then nonblocking/no-delay helpers660BC0/660C00. Current upstream call-site names the socket-size helper but its definition is absent in this newer SDK;library provenance,not body equivalence or a guessed production recovery.'),
    0x00676CC0: (36, 'gpiGetPeerByProfile; Traverse next+3C for matching profile and state105.'),
    0x00676CF0: (18, 'gpiFreeMessage; Free message buffer and clear its pointer.'),
    0x00676D10: (129, 'gpiAddPeer; Allocate64/zero; state100,profile,initiated,socket-1,time+300,message ArrayNew and prepend to connection peers.'),
    0x00676DA0: (69, 'gpiPeerGetSig; Add get-info operation,send request by operation id; on success peer state101.'),
    0x00676F30: (236, 'gpiPeerAddMessage; Construct m/type,len,msg newline/payload/NUL; enqueue buffer and time+300.'),
    0x00677020: (85, 'gpiPeerStartTransferMessage; Format m/type/xfer with integer plus two unsigned transfer identifiers; append to peer stream.'),
    0x00677080: (165, 'gpiPeerFinishTransferMessage; Null ->empty,len-1 ->strlen; len/msg header,payload,NUL; peer expiry+300.'),
    0x006773B0: (229, 'gpiProcessPeers; Accept listener socket,allocate accepting peer; iterate initiated/accepting/connected states; remove failures/expired peers.'),
    0x006774A0: (55, 'gpiTransferFree; Free message/baseDirectory/files array and clear owned members.'),
    0x006774E0: (17, 'gpiTransferCompare; Signed localID+14 subtraction.'),
    0x00677500: (19, 'gpiFreeFile; Free path and name of transfer file.'),
    0x00677520: (34, 'gpiFinishTransferMessage; Forward peer finish; update transfer lastSend from GetTickCount.'),
    0x00677550: (58, 'gpiInitTransfers; ArrayNew with gpiTransferFree; store connection+478; OOM error.'),
    0x00677590: (30, 'gpiCleanupTransfers; Existing transfer array free and clear connection+478.'),
    0x006775B0: (161, 'gpiNewTransfer; Zero68-byte record, file ArrayNew, next localID++,sender/profile,currentFile/throttle=-1;append and return last.'),
    0x00677660: (116, 'gpiNewReceiverTransfer; New transfer sender0,state1,copy three-word transferID,temporary path duplicate.'),
    0x006776E0: (44, 'gpiFreeTransfer; ArraySearch by localID comparator then delete found element.'),
    0x00677710: (84, 'gpiTransferError; Allocate/zero20-byte transfer callback arg; localID,error808; enqueue transfer callback.'),
    0x00677770: (220, 'gpiAddFileToTransfer; Zero124-byte file; strdup optional path and name; slash normalize; trailing slash directory flag; socket-1; append and return last.'),
    0x00677850: (363, 'gpiSendTransferRequest; Type200,version1,num,nameN,sizeN,mtimeN;message finish and lastSend timestamp.'),
    0x006779C0: (90, 'gpiFindTransferByTransferID; Array scan compares all three words of transferID+8.'),
    0x00677A30: (119, 'gpiSkipFile; Start skip transfer message0x80E; file/reason fields; finish empty payload and lastSend.'),
    0x00677AB0: (29, 'gpiSkipCurrentFile; Skip transfer currentFile then increment it.'),
    0x00677AD0: (788, 'gpiHandleSendRequest; Require callback;parse version/count;create receiver;reject unsafe names;size/mtime;construct request callback and totalSize.'),
    0x00677DF0: (295, 'gpiHandleSendReply; Sender-only version/result parse;accepted/rejected callback codes801..803;success state2,currentFile0.'),
    0x00678150: (578, 'gpiHandleEnd; Validate file index/current; receiver finalize MD5,close/remove on mismatch;end callback;increment file and finish transfer callback.'),
    0x006783A0: (413, 'gpiHandleData; Receiver file bounds/state;fwrite;MD5/progress update or close/remove/error;callback;skip current on write error.'),
    0x00678540: (422, 'gpiHandleSkip; Parse file/reason;current receiver close/remove;advance and emit callback;future files mark skip/error flags.'),
    0x006786F0: (267, 'gpiHandleTransferThrottle; Parse rate,store throttle;sender echoes rate;throttle callback809.'),
    0x00678800: (87, 'gpiHandleTransferCancel; Transfer state4;callback806.'),
    0x00678860: (161, 'gpiSendFileEnd; Type203,file index,optional md5 for nondirectory,empty finish and lastSend.'),
    0x00678910: (89, 'gpiSendFileData; Type204,file index,payload finish and lastSend.'),
    0x00678970: (170, 'gpiTransferPeerDestroyed; Transfer array scan matching peer: callback807 and state5.'),
    0x00678A20: (206, 'gpiTransfersHandlePong; Waiting transfer by profile: missing peer ->state5/callback804; otherwise store peer,send request,state1.'),
    0x00678AF0: (123, 'gpiSendTransferReply; Type201,version1,result,optional message or empty.'),
    0x00678B70: (320, 'gpiHandleTransferMessage; Parse xfer triple;request path or existing transfer+matching peer;switch201..207 to named handlers;error callback on refusal.'),
    0x00678D90: (892, 'gpiProcessCurrentFile; Skipped/directory/open/read/MD5 paths,8192-byte chunks,progress/end callbacks and current-file advancement.'),
    0x00679110: (384, 'gpiProcessTransfer; Sender timeout60000/keepalive240000;only queued-empty and throttle-enabled sends;finish callback805/state3.'),
    0x00679290: (71, 'gpiProcessTransfers; Iterate transfer array and process each;return0.'),
    0x006792E0: (135, 'gpiAddCallback; Allocate24-byte callback record,copy callback/param/arg,type,optional operationID;append to first/last singly linked queue.'),
    0x00679370: (374, 'gpiCallCallback; Invoke callback;type-dependent nested argument destruction then free arg and callback record.'),
    0x006794F0: (258, 'gpiProcessCallbacks; All callbacks drain detached lists including reentrant additions;selected operationID/error callbacks retain unmatched list.'),
    0x00679610: (117, 'gpiCallErrorCallback; Fatal sets connection flag;installed callback gets result/fatal/errorCode/borrowed errorString,then queued.'),
    0x0068AF50: (139, 'gviNewDevice; Allocate92-byte device and separate dataSize block;zero both,copy ID/hardware/types,allocation failure cleanup.'),
    0x0068AFE0: (19, 'gviFreeDevice; Free private data then device.'),
    0x0068B000: (19, 'gviDeviceUnplugged; If unplug callback installed call it then device free callback.'),
    0x0068B020: (17, 'gviNewDeviceList; ArrayNew pointer-sized entries and requested free callback.'),
    0x0068B040: (5, 'gviFreeDeviceList; Tail jump to GameSpy ArrayFree660810.'),
    0x0068B050: (19, 'gviAppendDeviceToList; Take device address and ArrayAppend660B10.'),
    0x0068B070: (5, 'gviGetNumDevices; Tail jump to ArrayLength59FA70.'),
    0x0068B080: (8, 'gviGetDevice; ArrayNth660630 then dereference stored device pointer.'),
    0x0068B090: (58, 'gviFindDeviceIndex; Linear pointer-equality scan of device array,not found-1.'),
    0x0068B0F0: (76, 'gviNewSourceList; Compute synchronization delay frames once;allocate/zero eight36-byte source records.'),
    0x0068B140: (70, 'gviClearSourceList; Eight stride36 records;free pending frames and decoder data for in-use entries,clear inUse.'),
    0x0068B190: (55, 'gviIsSourceTalking; Eight-source scan by inUse/source id,return isTalking.'),
    0x0068B1D0: (56, 'gviListTalkingSources; Copy source ids for inUse/talking up to caller max.'),
    0x0068B210: (147, 'gviAddSourceToList; Prefer unused else empty pending source;release old decoder,create new;reset stamps/average/list;store source id.'),
    0x0068B2B0: (221, 'gviAddPacketToSource; Frame count from encoded size;clock-offset-adjusted stamp;ordered pending-frame insertion,duplicate drop,copy encoded frames.'),
    0x0068B390: (426, 'gviAddPacketToSourceList; Find/add source,16-bit clock offset averaging with wrap and high/low watermark corrections,insert frames.'),
    0x0068B540: (269, 'gviWriteSourcesToBuffer; Zero output;iterate eight sources,decode matching frames,return frames,reap stale/finished sources;return any talking.'),
    0x0068B650: (16, 'gviFreeSourceList; Clear sources then gsifree.'),
    0x0068B660: (62, 'gviGetSamplesVolume; Max absolute signed16 sample then scale by1/32768;32768 negation remains signed16.'),
    0x0068B6A0: (102, 'gviIsOverThreshold; Threshold0 true; otherwise compare abs sample with threshold*32767.'),
    0x0068B710: (20, 'gviRoundUpToNearestMultiple; Signed remainder,nonzero adds base-remainder.'),
    0x0068B730: (14, 'gviRoundDownToNearestMultiple; Signed value-value%base.'),
    0x0068B740: (38, 'gviRoundToNearestMultiple; Remainder<base/2 rounds down;else up.'),
    0x0068B770: (19, 'gviMultiplyByBytesPerMillisecond; Integer multiply16000/divide1000.'),
    0x0068B790: (19, 'gviDivideByBytesPerMillisecond; Integer multiply1000/divide16000.'),
    0x0068B7B0: (137, 'gviSpeexInitialize; Only once;create encoder,init bitstream,query frame size and encoded bytes;set initialized flag.'),
    0x0068B840: (51, 'gviSpeexCleanup; If initialized destroy encoder/bitstream,clear initialized and encoder.'),
    0x0068B880: (6, 'gviSpeexGetSamplesPerFrame; Return160 samples.'),
    0x0068B890: (6, 'gviSpeexGetEncodedFrameSize; Return global encoded-frame size.'),
    0x0068B8A0: (63, 'gviSpeexNewDecoder; Create decoder,refuse null,set enhancement control;publish pointer.'),
    0x0068B8E0: (5, 'gviSpeexFreeDecoder; Raw original68B8E0 jumps738620,speex_decoder_destroy;matches registered decoder free callback. No copied decoder implementation.'),
    0x0068B8F0: (258, 'gviSpeexEncode; Convert160 signed16 samples to floats;reset bits,encode,write encoded-frame bytes.'),
    0x0068BA00: (84, 'gviSpeexDecodeAdd; Read encoded bits,decode float160,truncate and add into signed16 destination.'),
    0x0068BAA0: (135, 'keyrand; Mask growth;cards[rsum]+key[keypos],wrap keypos and add keysize;reject outside limit,mod after11 attempts.'),
    0x0068BB30: (61, 'GOAHashInit; Unkeyed inverse256-card permutation and rotor/ratchet/avalanche/plain/cipher seeds1/3/5/7/11.'),
    0x0068BB70: (164, 'GOACryptInit; Zero key ->GOAHashInit;otherwise identity deck,Fisher-Yates with keyrand;seed five state bytes from deck.'),
    0x0068BC20: (240, 'GOADecryptByte; Rotor/ratchet/avalanche updates,card swaps,plaintext/ciphertext XOR and state feedback.'),
    0x0068BD10: (40, 'GOADecrypt; Apply GOADecryptByte to each byte in-place.'),
    0x0068BD60: (410, 'gpiFailedOpCallback; Operation-type switch allocates/zeroes appropriate failure response,handles deleted profile id and queues callback.'),
    0x0068BF20: (165, 'gpiAddOperation; Allocate36-byte operation,type/data/blocking,connect id1 else rolling id>=2,callback,prepend and publish output.'),
    0x0068BFD0: (101, 'gpiDestroyOperation; Search operation decrements active searches,closes socket,frees buffers;free data then operation.'),
    0x0068C040: (65, 'gpiRemoveOperation; Unlink exact pointer from operation list then destroy it.'),
    0x0068C090: (61, 'gpiFindOperationByID; List scan id+18;optional output null on missing;Boolean result.'),
    0x0068C0D0: (44, 'gpiOperationsAreBlocking; Any blocking non-search operation ->true,else false.'),
    0x0068C100: (97, 'gpiProcessOperation; Dispatch types0,1,2,4,5 to connect/new/get/register/delete handlers;store nonzero result.'),
    0x0065E170: (108, 'gviFreeArrayDevice; calls 0x0068AFE0,0x0068B650'),
    0x0065E1E0: (164, 'gviHardwareStartup; calls 0x0068B020'),
    0x0065E290: (51, 'gviHardwareCleanup; calls 0x0068B040'),
    0x0065E2D0: (553, 'gviPlaybackDeviceThink; calls 0x0068B540,0x0068B730,0x0068B740,0x0068B790'),
    0x0065E500: (68, 'gviHardwareThink; calls 0x0068B000,0x0068B070,0x0068B080'),
    0x0065E630: (218, 'gviHardwareListDevices; upstream field/element iteration'),
    0x0065E720: (172, 'gviStartPlaybackDevice; upstream definition and established library caller 0x0065E7D0'),
    0x0065E7D0: (27, 'gviHardwareStartDevice; upstream call match gviStartPlaybackDevice'),
    0x0065E820: (53, 'gviHardwareIsDeviceStarted; upstream definition and established library caller 0x0065EE30'),
    0x0065E860: (80, 'gviSetPlaybackDeviceVolume; upstream definition and established library caller 0x0065E8B0'),
    0x0065E8B0: (37, 'gviHardwareSetDeviceVolume; upstream call match gviSetPlaybackDeviceVolume'),
    0x0065E8E0: (81, 'gviHardwareGetDeviceVolume; upstream definition and established library caller 0x0065EE30'),
    0x0065E940: (16, 'gviHardwareSetCaptureThreshold; upstream leaf field access'),
    0x0065E950: (7, 'gviHardwareGetCaptureThreshold; upstream leaf field access'),
    0x0065E960: (87, 'gviHardwareGetAvailableCaptureBytes; calls 0x0068B000'),
    0x0065E9C0: (661, 'gviHardwareCapturePacket; calls 0x0068B000,0x0068B660,0x0068B6A0'),
    0x0065EC60: (42, 'gviHardwarePlayPacket; calls 0x0068B390'),
    0x0065EC90: (19, 'gviHardwareIsSourceTalking; calls 0x0068B190'),
    0x0065ECB0: (26, 'gviHardwareListTalkingSources; calls 0x0068B1D0'),
    0x0065ECD0: (185, 'gviInitPlaybackDevice; calls 0x0068B710,0x0068B770'),
    0x0065ED90: (148, 'gviInitCaptureDevice; calls 0x0068B710,0x0068B770'),
    0x0065EE30: (346, 'gviHardwareNewDevice; calls 0x0068AF50,0x0068AFE0,0x0068B050,0x0068B0F0,0x0068B650'),
    0x0065EFA0: (25, 'gviCodecsCleanup; calls 0x0068B840'),
    0x0065EFC0: (84, 'gviSetCustomCodec; upstream call match gviFramesStartup'),
    0x0065F020: (19, 'gviNewDecoder; upstream definition and established library caller 0x0068B210'),
    0x0065F040: (12, 'gviFreeDecoder; upstream definition and established library caller 0x0068B140'),
    0x0065F050: (6, 'gviEncode; upstream definition and established library caller 0x0065E9C0'),
    0x0065F060: (10, 'gviDecodeAdd; upstream definition and established library caller 0x0068B540'),
    0x0065F080: (139, 'gviSetInternalCodec; calls 0x0068B7B0,0x0068B880,0x0068B890'),
    0x0065F110: (51, 'gviSetCodec; calls 0x0068B840'),
    0x0065F150: (16, 'gviIsFrameStampGT; upstream definition and established library caller 0x0068B2B0'),
    0x0065F160: (17, 'gviIsFrameStampGTE; upstream definition and established library caller 0x0068B540'),
    0x0065F180: (15, 'gviPutPendingFrame; upstream leaf field access'),
    0x0065F190: (33, 'gviGetPendingFrame; upstream definition and established library caller 0x0068B2B0'),
    0x0065F1C0: (35, 'gviFramesCleanup; upstream field/element iteration'),
    0x0065F1F0: (72, 'gviFramesStartup; upstream call match gviFramesCleanup'),
    0x0065F2B0: (18, 'FreeBucketSet; upstream call match TableFree'),
    0x006606D0: (60, 'ArrayMap; upstream definition and established library caller 0x00669DD0'),
    0x00660710: (77, 'ArrayMapBackwards2; upstream field/element iteration'),
    0x00660960: (99, 'ArrayReplaceAt; upstream definition and established library caller 0x00669CE0'),
    0x00660A80: (135, 'ArrayClear; upstream field/element iteration'),
    0x00660E80: (145, 'ghiFindFreeSlot; upstream field/element iteration'),
    0x00661200: (98, 'ghiCleanupConnections; upstream call match ghiEnumConnections'),
    0x00661460: (65, 'ghiCallProgressCallback; upstream definition and established library caller 0x006621B0'),
    0x00661F40: (95, 'ghiAppendToChunkHeaderBuffer; upstream definition and established library caller 0x00661FA0'),
    0x00661FA0: (519, 'ghiProcessIncomingFileData; upstream call match MSVCR71.dll!strchr,ghiAppendToChunkHeaderBuffer'),
    0x00662D90: (109, 'ghiPostGetNoFilesContentLength; upstream field/element iteration'),
    0x00662E00: (384, 'ghiPostGetHasFilesContentLength; upstream field/element iteration'),
    0x00663BA0: (21, 'ghiResetBuffer; upstream definition and established library caller 0x006621B0'),
    0x00667220: (67, 'FIFORemove; upstream field/element iteration'),
    0x00667270: (492, 'QEStartQuery; upstream integer constant/operation'),
    0x006674D0: (4, 'SBQueryEngineSetPublicIP; upstream leaf field access'),
    0x00667530: (158, 'SBQueryEngineUpdateServer; upstream call match QEStartQuery'),
    0x006675D0: (69, 'SBQueryEngineUpdateServerByIP; upstream call match SBQueryEngineUpdateServer'),
    0x00667620: (389, 'ParseSingleQR2Reply; upstream literal reference'),
    0x006677B0: (111, 'ParseSingleGOAReply; upstream call match FIFORemove,MSVCR71.dll!strstr'),
    0x00667820: (294, 'ProcessIncomingReplies; upstream call match ParseSingleGOAReply,ParseSingleQR2Reply'),
    0x00667950: (110, 'TimeoutOldQueries; upstream callback dispatch'),
    0x006679C0: (62, 'QueueNextQueries; upstream call match QEStartQuery'),
    0x00667A00: (60, 'SBQueryEngineThink; upstream call match ProcessIncomingReplies,QueueNextQueries,TimeoutOldQueries'),
    0x00667A50: (35, 'SBQueryEngineRemoveServerFromFIFOs; upstream call match FIFORemove'),
    0x00667A80: (368, 'prevKeyCompare; upstream definition and established library caller 0x00667C00'),
    0x00667C00: (96, 'IntKeyCompare; upstream call match prevKeyCompare'),
    0x00667C60: (205, 'FloatKeyCompare; upstream call match prevKeyCompare'),
    0x00667D30: (143, 'StrCaseKeyCompare; upstream call match prevKeyCompare'),
    0x00667DD0: (107, 'StrNoCaseKeyCompare; upstream call match prevKeyCompare'),
    0x00667F30: (47, 'SBServerListAppendServer; upstream callback dispatch'),
    0x00667F60: (100, 'SBServerListFindServerByIP; upstream field/element iteration'),
    0x00667FD0: (75, 'SBServerListRemoveAt; upstream callback dispatch'),
    0x00668040: (57, 'SBFreeDeadList; upstream field/element iteration'),
    0x00668080: (133, 'SBServerListClear; upstream call match ArrayClear'),
    0x00668110: (92, 'SBRefStr; upstream call match TableEnter'),
    0x006681B0: (24, 'NTSLengthSB; upstream definition and established library caller 0x00667620'),
    0x006681D0: (64, 'StringHash; upstream definition and established library caller 0x00668210'),
    0x00668210: (290, 'ServerListConnect; upstream call match MSVCR71.dll!sprintf,StringHash'),
    0x00668340: (68, 'BufferAddNTS; upstream definition and established library caller 0x006694D0'),
    0x00668390: (53, 'BufferAddInt; upstream definition and established library caller 0x006694D0'),
    0x006683D0: (149, 'SetupListChallenge; upstream call match MSVCR71.dll!rand'),
    0x00668470: (121, 'FreePopularValues; upstream field/element iteration'),
    0x006684F0: (123, 'FreeKeyList; upstream field/element iteration'),
    0x00668570: (87, 'SBServerListDisconnect; upstream call match FreeKeyList,FreePopularValues'),
    0x006685D0: (43, 'SBServerListCleanup; upstream call match SBServerListClear,SBServerListDisconnect'),
    0x00668600: (109, 'InitCryptKey; calls 0x0068BB70'),
    0x00668670: (84, 'FullRulesPresent; upstream definition and established library caller 0x006689B0'),
    0x006686D0: (154, 'AllKeysPresent; upstream field/element iteration'),
    0x00668770: (58, 'ParseServerIPPort; upstream definition and established library caller 0x006689B0'),
    0x006687B0: (494, 'ParseServer; upstream field/element iteration'),
    0x006689B0: (253, 'IncomingListParseServer; upstream call match AllKeysPresent,FullRulesPresent,ParseServer,ParseServerIPPort,SBServerListAppendServer'),
    0x00668AB0: (7, 'SBLastListErrorA; upstream leaf field access'),
    0x00668AC0: (875, 'ProcessMainListData; calls 0x0068BD10'),
    0x00668E40: (205, 'ProcessPushKeyList; upstream call match FreeKeyList,SBRefStr'),
    0x00668F10: (285, 'ProcessPlayerSearch; upstream callback dispatch'),
    0x00669030: (185, 'ProcessAdHocData; upstream field/element iteration'),
    0x006690F0: (209, 'ProcessPushServer; upstream call match ParseServer,SBServerListAppendServer,SBServerListFindServerByIP'),
    0x006691D0: (318, 'ProcessLanData; upstream call match SBServerListFindServerByIP'),
    0x00669310: (268, 'SBServerListInit; upstream call match MSVCR71.dll!srand'),
    0x00669420: (166, 'ErrorDisconnect; upstream call match MSVCR71.dll!strncmp,SBServerListDisconnect'),
    0x006694D0: (587, 'SBServerListConnectAndQuery; upstream call match BufferAddInt,BufferAddNTS,SBServerListDisconnect,ServerListConnect,SetupListChallenge'),
    0x00669720: (334, 'SBServerListGetLANList; upstream literal reference'),
    0x00669870: (308, 'ProcessAdHocData; upstream call match ErrorDisconnect,MSVCR71.dll!memmove,ProcessPlayerSearch,ProcessPushKeyList,ProcessPushServer'),
    0x006699C0: (174, 'ProcessIncomingData; calls 0x0068BD10'),
    0x00669A70: (43, 'SBListThink; upstream call match ProcessIncomingData,ProcessLanData,SBFreeDeadList'),
    0x00669AA0: (188, 'SendWithRetry; upstream call match ErrorDisconnect,SBServerListConnectAndQuery'),
    0x00669B70: (119, 'SBGetServerRulesFromMaster; upstream call match SBServerListConnectAndQuery,SendWithRetry'),
    0x00669BF0: (105, 'TableNew2; upstream field/element iteration'),
    0x00669C60: (53, 'TableFree; upstream definition and established library caller 0x0065F2B0'),
    0x00669CE0: (76, 'TableEnter; upstream call match ArrayReplaceAt'),
    0x00669DD0: (60, 'TableMap; upstream call match ArrayMap'),
    0x00669E10: (56, 'TableMapSafe2; upstream call match ArrayMapBackwards2'),
    0x00669F20: (190, 'gs_encode; upstream field/element iteration'),
    0x0066A920: (159, 'qr_process_client_message; upstream callback dispatch'),
    0x0066AA80: (62, 'qr2_expire_ip_verify; upstream field/element iteration'),
    0x0066E9A0: (77, 'gpiDestroy; calls 0x00677590'),
    0x0066E9F0: (22, 'gpiResetProfile; upstream definition and established library caller 0x0066EA10'),
    0x0066EA10: (350, 'gpiReset; calls 0x0068C040'),
    0x0066EE40: (296, 'gpiProcess; calls 0x0066EB70,0x00670160,0x006773B0,0x00679290,0x006794F0,0x0068BD60,0x0068C040,0x0068C090'),
    0x0066EF70: (426, 'gpiInitialize; calls 0x00673560,0x00677550'),
    0x0066F120: (33, 'strzcpy; upstream call match MSVCR71.dll!strncpy'),
    0x0066F150: (104, 'gpiValueForKey; upstream call match MSVCR71.dll!strstr'),
    0x0066F1C0: (47, 'gpiSetError; upstream definition and established library caller 0x0066EB70'),
    0x0066F1F0: (28, 'gpiSetErrorString; upstream definition and established library caller 0x005AFC50'),
    0x0066F3A0: (200, 'gpiReadKeyAndValue; calls 0x00679610'),
    0x006701D0: (160, 'gpiFreeProfileInfo; upstream call match gpiRemoveProfile'),
    0x00670270: (408, 'gpiDisconnect; calls 0x006753B0,0x006753E0,0x00675820,0x00676B00,0x0068C040'),
    0x00670720: (139, 'gpiInitSearchData; upstream literal reference'),
    0x006707B0: (95, 'gpiStartSearch; calls 0x006705E0,0x0068BF20'),
    0x00670810: (304, 'gpiProfileSearch; upstream literal reference'),
    0x00670940: (220, 'gpiGetUserNicks; upstream literal reference'),
    0x00670A20: (119, 'gpiCheckUser; upstream call match gpiInitSearchData,gpiStartSearch,strzcpy'),
    0x00670AA0: (70, 'gpiSuggestUniqueNick; upstream call match gpiInitSearchData,gpiStartSearch,strzcpy'),
    0x00672190: (250, 'gpiProcessSearches; calls 0x00670AF0,0x0068C040'),
    0x00672290: (150, 'gpiSendRegisterUniqueNick; calls 0x006753B0,0x006753E0'),
    0x00672330: (105, 'gpiRegisterUniqueNick; calls 0x0068BF20'),
    0x00672480: (12, 'gpiProfilesTableHash; upstream definition and established library caller 0x00672500'),
    0x00672490: (15, 'gpiProfilesTableCompare; upstream definition and established library caller 0x00672500'),
    0x006724A0: (87, 'gpiProfilesTableFree; calls 0x00674A50'),
    0x00672500: (70, 'gpiInitProfiles; upstream integer constant/operation'),
    0x00672550: (177, 'gpiReadDiskKeyValue; upstream call match MSVCR71.dll!fgetc'),
    0x00672980: (49, 'gpiGetProfile; upstream definition and established library caller 0x00674900'),
    0x00672AB0: (48, 'gpiRemoveProfileByID; upstream definition and established library caller 0x0066FC00'),
    0x00672AE0: (13, 'gpiRemoveProfile; upstream definition and established library caller 0x006701D0'),
    0x00672AF0: (168, 'gpiCheckProfileForUser; upstream definition and established library caller 0x00672E50'),
    0x00672BA0: (14, 'gpiProfileMapCallback; upstream callback dispatch'),
    0x00672BB0: (51, 'gpiProfileMap; upstream call match TableMapSafe2'),
    0x00672BF0: (41, 'gpiCanFreeProfile; upstream definition and established library caller 0x00677130'),
    0x00672C20: (141, 'gpiSaveDiskProfiles; calls 0x00669E10'),
}


# Additional linked vendor routines use explicit library names under the same
# whole-image hash and per-entry size/range contract.
REVIEWED_VENDOR_BODIES = {
    0x00738200: (66, 'Speex', 'speex_bits_init; upstream call match speex_alloc'),
    0x00738250: (14, 'Speex', 'speex_bits_destroy; upstream call match speex_free'),
    0x00738260: (43, 'Speex', 'speex_bits_reset; upstream field/element iteration'),
    0x00738420: (114, 'Speex', 'speex_bits_unpack_unsigned; upstream field/element iteration'),
    0x007384A0: (49, 'Speex', 'speex_bits_peek; upstream definition and established library caller 0x0073E750'),
    0x007384E0: (70, 'Speex', 'speex_bits_advance; upstream definition and established library caller 0x00743770'),
    0x00738530: (28, 'Speex', 'speex_bits_remaining; upstream definition and established library caller 0x0073E750'),
    0x00738550: (128, 'Speex', 'speex_bits_write; calls 0x00738320'),
    0x007385D0: (3, 'Speex', 'speex_encoder_init; upstream callback dispatch'),
    0x007385E0: (3, 'Speex', 'speex_decoder_init; upstream callback dispatch'),
    0x007385F0: (5, 'Speex', 'speex_encoder_destroy; upstream callback dispatch'),
    0x00738600: (18, 'Speex', 'speex_encode; upstream callback dispatch'),
    0x00738620: (5, 'Speex', 'speex_decoder_destroy; upstream callback dispatch'),
    0x00738630: (18, 'Speex', 'speex_decode; upstream callback dispatch'),
    0x00738650: (18, 'Speex', 'speex_encoder_ctl; upstream callback dispatch'),
    0x00738670: (18, 'Speex', 'speex_decoder_ctl; upstream callback dispatch'),
    0x00738750: (11, 'Speex', 'speex_mode_query; upstream callback dispatch'),
    0x0073C5A0: (13, 'Speex', 'speex_alloc; upstream call match MSVCR71.dll!calloc'),
    0x0073C5B0: (12, 'Speex', 'speex_realloc; upstream call match MSVCR71.dll!realloc'),
    0x0073C5C0: (9, 'Speex', 'speex_free; upstream call match MSVCR71.dll!free'),
    0x0073C5D0: (22, 'Speex', 'speex_move; upstream call match MSVCR71.dll!memmove'),
    0x0073C620: (25, 'Speex', 'speex_warning; upstream literal reference'),
    0x0073C640: (26, 'Speex', 'speex_warning_int; upstream literal reference'),
    0x0073C660: (83, 'Speex', 'speex_rand_vec; upstream call match MSVCR71.dll!rand'),
    0x0073C6C0: (45, 'Speex', 'speex_rand; upstream call match MSVCR71.dll!rand'),
    0x0073C6F0: (124, 'Speex', 'vbr_init; upstream definition and established library caller 0x00741500'),
    0x0073C770: (1617, 'Speex', 'vbr_analysis; upstream numeric loop'),
    0x0073CDD0: (1298, 'Speex', 'sb_encoder_init; upstream call match speex_alloc,speex_encoder_ctl,speex_encoder_init'),
    0x0073D2F0: (19, 'Speex', 'sb_encoder_destroy; upstream call match speex_encoder_destroy,speex_free'),
    0x0073E300: (490, 'Speex', 'sb_decoder_init; upstream call match speex_alloc,speex_decoder_ctl,speex_decoder_init'),
    0x0073E4F0: (19, 'Speex', 'sb_decoder_destroy; upstream call match speex_decoder_destroy,speex_free'),
    0x0073F9F0: (417, 'Speex', 'lsp_quant; upstream numeric loop'),
    0x0073FBA0: (486, 'Speex', 'lsp_weight_quant; upstream numeric loop'),
    0x00741500: (1364, 'Speex', 'nb_encoder_init; upstream call match speex_alloc,vbr_init'),
    0x00741A60: (22, 'Speex', 'nb_encoder_destroy; upstream call match speex_free'),
    0x00743150: (586, 'Speex', 'nb_decoder_init; upstream call match comp_filter_mem_init,speex_alloc'),
    0x007433A0: (5, 'Speex', 'nb_decoder_destroy; upstream call match speex_free'),
    0x007433B0: (940, 'Speex', 'nb_decode_lost; upstream call match bw_lpc,filter_mem2,iir_mem2,speex_move,speex_rand'),
    0x00744BF0: (3831, 'Speex', 'split_cb_search_shape_sign; calls 0x00738320'),
    0x00745B00: (479, 'Speex', 'split_cb_shape_sign_unquant; upstream call match speex_bits_unpack_unsigned'),
    0x00745CF0: (215, 'Speex', 'noise_codebook_quant; upstream call match residue_percep_zero'),
    0x00745DD0: (20, 'Speex', 'noise_codebook_unquant; upstream call match speex_rand_vec'),
    0x00745DF0: (104, 'Speex', 'inner_prod; upstream numeric loop'),
    0x00745E60: (1229, 'Speex', 'open_loop_nbest_pitch; upstream call match inner_prod'),
    0x00746340: (2963, 'Speex', 'pitch_gain_search_3tap; upstream call match inner_prod,syn_percep_zero'),
    0x00746EE0: (696, 'Speex', 'pitch_search_3tap; calls 0x00738320'),
    0x007471A0: (1088, 'Speex', 'pitch_unquant_3tap; upstream call match speex_bits_unpack_unsigned'),
    0x007475E0: (174, 'Speex', 'forced_pitch_quant; upstream numeric loop'),
    0x007476A0: (191, 'Speex', 'forced_pitch_unquant; upstream numeric loop'),
    0x00747770: (6, 'zlib', 'get_crc_table; CRC-32 table getter; all 256 polynomial-table words match'),
    0x0074A080: (174, 'Speex', 'bw_lpc; upstream numeric loop'),
    0x0074A130: (351, 'Speex', 'filter_mem2; upstream numeric loop'),
    0x0074A290: (239, 'Speex', 'iir_mem2; upstream numeric loop'),
    0x0074A380: (250, 'Speex', 'fir_mem2; upstream numeric loop'),
    0x0074A480: (100, 'Speex', 'syn_percep_zero; upstream call match filter_mem2,iir_mem2'),
    0x0074A4F0: (100, 'Speex', 'residue_percep_zero; upstream call match filter_mem2,fir_mem2'),
    0x0074A560: (711, 'Speex', 'qmf_decomp; upstream numeric loop'),
    0x0074A830: (569, 'Speex', 'fir_mem_up; upstream numeric loop'),
    0x0074AA70: (21, 'Speex', 'comp_filter_mem_init; upstream leaf field access'),
    0x0074AA90: (1175, 'Speex', 'comb_filter; upstream numeric loop'),
    0x0074AF30: (260, 'Speex', 'cheb_poly_eva; upstream numeric loop'),
    0x0074B040: (904, 'Speex', 'lpc_to_lsp; upstream call match cheb_poly_eva'),
    0x0074B3D0: (586, 'Speex', 'lsp_to_lpc; upstream numeric loop'),
    0x0074B620: (406, 'Speex', 'lsp_enforce_margin; upstream numeric loop'),
    0x0074B9D0: (185, 'Speex', '_spx_autocorr; upstream numeric loop'),
    0x0074BA90: (229, 'Speex', 'vq_index; upstream numeric loop'),
    0x0074BB80: (501, 'Speex', 'vq_nbest; upstream numeric loop'),
    0x0074BD80: (556, 'Speex', 'vq_nbest_sign; upstream numeric loop'),
    0x0074BFC0: (181, 'Speex', 'speex_inband_handler; upstream call match speex_bits_advance,speex_bits_unpack_unsigned'),
    0x0074C080: (33, 'Speex', 'speex_default_user_handler; upstream call match speex_bits_advance,speex_bits_unpack_unsigned'),
}


def reviewed_evidence(pe, metadata, ranges):
    """Classify only individually reviewed entries from the hash-bound image."""
    if hashlib.sha256(pe.data).hexdigest() != REVIEWED_SHA256:
        return {}, {}
    generated, libraries = {}, {}
    for address, (size, status, detail) in REVIEWED_BODIES.items():
        if address not in metadata:
            continue
        if (int(metadata[address]["size"]) != size or
                sum(n for _, n in ranges.get(address, ())) != size):
            raise ValueError("reviewed body size/ranges mismatch: " + console.hx(address))
        via = f"{console.hx(address)}; {detail}; sha256:{REVIEWED_SHA256}"
        if status == "generated":
            generated[address] = {("reviewed-generated", via)}
        elif status == "library":
            libraries[address] = [("stl", "reviewed-body", via)]
        else:
            raise ValueError("invalid reviewed body status: " + status)
    for address, (size, detail) in REVIEWED_GAMESPY_BODIES.items():
        if address not in metadata:
            continue
        if (int(metadata[address]["size"]) != size or
                sum(n for _, n in ranges.get(address, ())) != size):
            raise ValueError("reviewed GameSpy body size/ranges mismatch: " + console.hx(address))
        via = f"{console.hx(address)}; {detail}; sha256:{REVIEWED_SHA256}"
        libraries[address] = [("GameSpy", "reviewed-body", via)]
    for address, (size, library, detail) in REVIEWED_VENDOR_BODIES.items():
        if address not in metadata:
            continue
        if (int(metadata[address]["size"]) != size or
                sum(n for _, n in ranges.get(address, ())) != size):
            raise ValueError("vendor body size/ranges mismatch: " + console.hx(address))
        if library not in set(LIBRARIES.values()):
            raise ValueError("invalid vendor library: " + library)
        via = f"{console.hx(address)}; {detail}; sha256:{REVIEWED_SHA256}"
        libraries[address] = [(library, "reviewed-body", via)]
    return generated, libraries


def source_library(path):
    parts = Path(path).parts
    if len(parts) < 4 or parts[:3] != ("Code", "BF2", "External"):
        return ""
    if parts[3:5] == ("gameswf", "SwiffPlayer"):
        return ""  # Engine integration, rather than the upstream player.
    return LIBRARIES.get(parts[3], "")


def rows(path):
    with path.open(newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def verify_image(path, export, image):
    metadata = rows(export / "effects-image.tsv")
    if (len(metadata) != 1 or metadata[0]["image"].lower() != image.lower() or
            not metadata[0]["language"].startswith("x86:LE:32:") or
            metadata[0]["sha256"].lower() != hashlib.sha256(path.read_bytes()).hexdigest()):
        raise ValueError("image/export identity mismatch: " + image)


def import_target(ins, pe, funcs):
    """Resolve an import operand or an exact jump-only import wrapper."""
    if len(ins.ops) != 1:
        return ""
    slot = console.memory(ins.ops[0], {})
    if slot in pe.imports:
        return pe.imports[slot]
    target = console.number(ins.ops[0])
    body = funcs.get(target, [])
    # MSVC emits the otherwise empty frame around operator delete's import jump.
    if [(i.mnemonic, i.ops) for i in body[:3]] == [
            ("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP")), ("POP", ("EBP",))]:
        body = body[3:]
    if len(body) == 1 and body[0].mnemonic == "JMP":
        return pe.imports.get(console.memory(body[0].ops[0], {}), "")
    return ""


def exit_registrars(pe, funcs):
    """Attest MSVC's onexit wrapper and its exact Boolean-to-status adapter."""
    onexit = set()
    for a, ins in funcs.items():
        if len(ins) != 9:
            continue
        sh = [(i.mnemonic, i.ops) for i in ins]
        if not (sh[0][0] == "CMP" and sh[0][1][1:] == ("-0x1",) and
                sh[1] == ("JNZ", (console.hx(ins[3].address).lower(),)) and
                sh[2][0] == "JMP" and import_target(ins[2], pe, funcs).endswith("!_onexit") and
                all(sh[n][0] == "PUSH" for n in (3, 4)) and
                sh[5] == ("PUSH", ("dword ptr [ESP + 0xc]",)) and
                sh[6][0] == "CALL" and import_target(ins[6], pe, funcs).endswith("!__dllonexit") and
                sh[7:] == [("ADD", ("ESP", "0xc")), ("RET", ())]):
            continue
        first, last = console.number(ins[4].ops[0]), console.number(ins[3].ops[0])
        if console.memory(ins[0].ops[0], {}) == first and pe.section(last or 0) == ".data":
            onexit.add(a)
    result = set(onexit)
    for a, ins in funcs.items():
        if len(ins) == 8 and console.number(ins[1].ops[0]) in onexit and [
                (i.mnemonic, i.ops) for n, i in enumerate(ins) if n != 1] == [
                ("PUSH", ("dword ptr [ESP + 0x4]",)), ("NEG", ("EAX",)),
                ("SBB", ("EAX", "EAX")), ("NEG", ("EAX",)),
                ("POP", ("ECX",)), ("DEC", ("EAX",)), ("RET", ())]:
            result.add(a)
    return result


def unwind_actions(pe, funcs):
    """Require a SafeSEH handler to dispatch a valid EH3 FuncInfo to the CRT."""
    actions = collections.defaultdict(set)
    for handler in pe.safe_seh:
        ins = funcs.get(handler, [])
        if (len(ins) != 2 or ins[0].mnemonic != "MOV" or ins[0].ops[0] != "EAX" or
                ins[1].mnemonic != "JMP" or
                not import_target(ins[1], pe, funcs).endswith("!__CxxFrameHandler")):
            continue
        info = console.number(ins[0].ops[1])
        if pe.section(info or 0) not in (".rdata", ".data") or pe.dword(info) not in (0x19930520, 0x19930521, 0x19930522):
            continue
        count, table = pe.dword(info + 4), pe.dword(info + 8)
        if count is None or count > 4096 or (count and pe.section(table or 0) not in (".rdata", ".data")):
            continue
        for n in range(count):
            slot = table + 8 * n + 4
            target = pe.dword(slot)
            if target in funcs and pe.section(target) == ".text":
                actions[target].add(slot)
    return actions


def catch_actions(pe, funcs):
    """EH3 HandlerType.addressOfHandler entries denote separate catch funclets."""
    actions = collections.defaultdict(set)
    for handler in pe.safe_seh:
        ins = funcs.get(handler, [])
        if (len(ins) != 2 or ins[0].mnemonic != "MOV" or ins[0].ops[0] != "EAX" or
                ins[1].mnemonic != "JMP" or
                not import_target(ins[1], pe, funcs).endswith("!__CxxFrameHandler")):
            continue
        info = console.number(ins[0].ops[1])
        if pe.section(info or 0) not in (".rdata", ".data") or pe.dword(info) not in (0x19930520, 0x19930521, 0x19930522):
            continue
        count, table = pe.dword(info + 12), pe.dword(info + 16)
        if count is None or count > 4096 or (count and pe.section(table or 0) not in (".rdata", ".data")):
            continue
        for n in range(count):
            catches, types = pe.dword(table + n * 20 + 12), pe.dword(table + n * 20 + 16)
            if catches is None or catches > 256 or pe.section(types or 0) not in (".rdata", ".data"):
                continue
            for k in range(catches):
                slot = types + k * 16 + 12
                target = pe.dword(slot)
                if target in funcs and pe.section(target) == ".text":
                    actions[target].add(slot)
    return actions


def scalar_deleting(ins, pe, funcs):
    """Recognize complete MSVC wrappers, including the no-frame variant.

    The only conditional branch tests bit zero of the incoming delete flag. Its
    taken edge skips exactly the call of the imported scalar operator delete.
    A single unconditional destructor call receives the original this pointer.
    No arbitrary prefix or trailing instructions are accepted.
    """
    framed = len(ins) >= 2 and [(i.mnemonic, i.ops) for i in ins[:2]] == [
        ("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP"))]
    b = ins[2:] if framed else ins
    if len(b) != (11 if framed else 10):
        return False
    expected = [("PUSH", ("ESI",)), ("MOV", ("ESI", "ECX"))]
    if [(i.mnemonic, i.ops) for i in b[:2]] != expected or b[2].mnemonic != "CALL":
        return False
    if console.number(b[2].ops[0]) not in funcs:
        return False
    arg = "byte ptr [EBP + 0x8]" if framed else "byte ptr [ESP + 0x8]"
    if (b[3].mnemonic, b[3].ops) != ("TEST", (arg, "0x1")):
        return False
    tail = [("MOV", ("EAX", "ESI")), ("POP", ("ESI",))]
    if framed:
        tail.append(("POP", ("EBP",)))
    tail.append(("RET", ("0x4",)))
    return (b[4].mnemonic == "JZ" and console.number(b[4].ops[0]) == b[7].address and
            (b[5].mnemonic, b[5].ops) == ("PUSH", ("ESI",)) and b[6].mnemonic == "CALL" and
            ("!??3@" in import_target(b[6], pe, funcs) or
             "!?bf_free@memory@" in import_target(b[6], pe, funcs)) and
            [(i.mnemonic, i.ops) for i in b[7:]] == tail)


def exit_instruction_bytes(i):
    """Encode only the immediate/direct x86 forms used by exit evidence."""
    if len(i.ops) != 1:
        return b""
    target = console.number(i.ops[0])
    if i.mnemonic == "PUSH" and target is not None:
        return b"\x68" + struct.pack("<I", target)
    if i.mnemonic in ("CALL", "JMP"):
        if target is not None:
            return (b"\xe8" if i.mnemonic == "CALL" else b"\xe9") + struct.pack(
                "<I", (target - i.address - 5) & 0xffffffff)
        slot = console.memory(i.ops[0], {})
        if slot is not None:
            return (b"\xff\x15" if i.mnemonic == "CALL" else b"\xff\x25") + struct.pack("<I", slot)
    return b""


def exit_bytes_match(pe, address, expected):
    offset = pe.off(address)
    return offset is not None and bool(expected) and pe.data[offset:offset + len(expected)] == expected


def exit_registration_bytes(pe, push, call):
    """Attest the whole push-to-call span, including gaps in instruction exports.

    The intervening byte grammar permits only MOV reg32,imm32 (except ESP),
    MOV absolute-data,EAX and MOV absolute-data,reg32. These cannot replace the
    pushed callback or alter ESP. No unexported instruction is ignored.
    """
    if not (exit_bytes_match(pe, push.address, exit_instruction_bytes(push)) and
            exit_bytes_match(pe, call.address, exit_instruction_bytes(call))):
        return False
    start, end = pe.off(push.address + 5), pe.off(call.address)
    if start is None or end is None or end < start:
        return False
    raw, n = pe.data[start:end], 0
    while n < len(raw):
        op = raw[n]
        if 0xb8 <= op <= 0xbf and op != 0xbc and n + 5 <= len(raw):
            n += 5
            continue
        size = 5 if op == 0xa3 else 6 if (op == 0x89 and n + 6 <= len(raw) and
                                        raw[n + 1] & 0xc7 == 0x05) else 0
        if not size or n + size > len(raw):
            return False
        address = struct.unpack_from("<I", raw, n + size - 4)[0]
        if any(pe.section(address + k) != ".data" for k in range(4)):
            return False
        n += size
    return True


def static_exit_shape(ins, pe, funcs):
    """Recognize complete static tail cleanups or a null-checked vector release.

    A tail cleanup is exactly MOV ECX, writable-static; JMP to an exported
    function entry or import. The vector form loads a writable pointer triple,
    skips imported operator delete/bf_free on null, balances its pushed argument,
    then zeros all three words. Require the complete 10/11-byte tail or 49-byte
    vector encoding. The export may omit the vector's ADD ESP,4, but its bytes
    must still be present at exactly +15; no other export gaps are accepted.
    No address interval, function name, prefix, or neighbouring body qualifies.
    These shapes only classify when static_exit_callbacks also proves registration.
    """
    sh = [(i.mnemonic, i.ops) for i in ins]
    if (len(ins) == 2 and ins[0].mnemonic == "MOV" and len(ins[0].ops) == 2 and
            ins[0].ops[0] == "ECX" and
            pe.section(console.number(ins[0].ops[1]) or 0) == ".data" and
            ins[1].mnemonic == "JMP" and len(ins[1].ops) == 1):
        target = console.number(ins[1].ops[0])
        raw = b"\xb9" + struct.pack("<I", console.number(ins[0].ops[1])) + exit_instruction_bytes(ins[1])
        return "static-tail" if (ins[1].address == ins[0].address + 5 and
                                 exit_bytes_match(pe, ins[0].address, raw) and
                                 (target in funcs and pe.section(target) == ".text" or
                                  import_target(ins[1], pe, funcs))) else ""
    if len(ins) == 10 and sh[5] == ("ADD", ("ESP", "0x4")) and ins[5].address == ins[0].address + 15:
        ins = ins[:5] + ins[6:]
        sh = [(i.mnemonic, i.ops) for i in ins]
    if len(ins) != 9 or sh[0][0] != "MOV" or len(sh[0][1]) != 2 or sh[0][1][0] != "EAX":
        return ""
    base = console.memory(ins[0].ops[1], {})
    if base is None or any(pe.section(base + n) != ".data" for n in (0, 4, 8)):
        return ""
    if not (sh[1] == ("TEST", ("EAX", "EAX")) and ins[2].mnemonic == "JZ" and
            console.number(ins[2].ops[0]) == ins[5].address and
            sh[3] == ("PUSH", ("EAX",)) and ins[4].mnemonic == "CALL" and
            ("!??3@" in import_target(ins[4], pe, funcs) or
             "!?bf_free@memory@" in import_target(ins[4], pe, funcs)) and
            sh[-1] == ("RET", ())):
        return ""
    for i, offset in zip(ins[5:8], (0, 4, 8)):
        if not (i.mnemonic == "MOV" and len(i.ops) == 2 and
                console.memory(i.ops[0], {}) == base + offset and i.ops[1] == "0x0"):
            return ""
    entry = ins[0].address
    if [i.address - entry for i in ins] != [0, 5, 7, 9, 10, 18, 28, 38, 48]:
        return ""
    raw = (b"\xa1" + struct.pack("<I", base) + b"\x85\xc0\x74\x09\x50" +
           exit_instruction_bytes(ins[4]) + b"\x83\xc4\x04" +
           b"".join(b"\xc7\x05" + struct.pack("<I", base + n) + b"\0" * 4 for n in (0, 4, 8)) + b"\xc3")
    return "static-vector" if len(raw) == 49 and exit_bytes_match(pe, entry, raw) else ""


def static_exit_callbacks(pe, funcs, registrars):
    """Follow constant exit callbacks in every function, including lazy statics.

    Unlike the CRT-entry rule, registration need not occur in an _initterm
    member. Require a straight-line immediate PUSH of the callback, followed
    within 64 bytes by a call to a proved registrar/import. The entire byte span
    must satisfy exit_registration_bytes, including unexported instructions.
    The callback must
    have a complete static_exit_shape. Registration alone cannot classify an
    arbitrary source-defined callback. Evidence records both caller and call.
    """
    claims = collections.defaultdict(set)
    shapes = {a: static_exit_shape(ins, pe, funcs) for a, ins in funcs.items()}
    for caller, ins in funcs.items():
        pending = None
        for i in ins:
            if i.mnemonic == "PUSH":
                a = console.number(i.ops[0])
                pending = (a, i) if shapes.get(a) else None
            elif i.mnemonic == "CALL":
                if pending and 0 < i.address - pending[1].address < 64:
                    target = console.number(i.ops[0])
                    imported = import_target(i, pe, funcs)
                    if (target in registrars or imported.endswith(("!atexit", "!_onexit", "!__cxa_atexit"))) and exit_registration_bytes(pe, pending[1], i):
                        a = pending[0]
                        claims[a].add(("exit-registration", f"{console.hx(i.address)}; caller {console.hx(caller)}; {shapes[a]}"))
                pending = None
            elif (i.mnemonic not in ("MOV", "LEA", "NOP", "CMP", "TEST") or
                  i.mnemonic in ("MOV", "LEA") and i.ops and
                  i.ops[0] not in console.REGS - {"ESP"} and
                  pe.section(console.memory(i.ops[0], {}) or 0) != ".data"):
                pending = None
    return claims


def generated(pe, funcs, references):
    claims = collections.defaultdict(set)
    for slot, a in console.crt_initializers(pe, funcs):
        if a in funcs:
            claims[a].add(("init-table", console.hx(slot)))
    registrars = exit_registrars(pe, funcs)
    for init in list(claims):
        def call(i, regs, stack, mem, stores):
            direct = console.number(i.ops[0])
            imported = import_target(i, pe, funcs)
            if direct in registrars or imported.endswith(("!atexit", "!_onexit", "!__cxa_atexit")):
                a = stack[-1] if stack else None
                if a in funcs and pe.section(a) == ".text":
                    claims[a].add(("exit-registration", console.hx(i.address)))
        console.walk(funcs[init], on_call=call)
    for a, evidence in static_exit_callbacks(pe, funcs, registrars).items():
        claims[a].update(evidence)
    for evidence, actions in (("eh-unwind", unwind_actions(pe, funcs)),
                              ("eh-catch-funclet", catch_actions(pe, funcs))):
        for a, slots in actions.items():
            refs = references.get(a, [])
            # Require positive table reference evidence; absence of ordinary calls
            # alone is insufficient. Reject references to any interior entry too.
            if refs and all(target == a and src in slots for target, src in refs):
                claims[a].add((evidence, ";".join(map(console.hx, sorted(slots)))))
    for a, ins in funcs.items():
        if scalar_deleting(ins, pe, funcs):
            claims[a].add(("scalar-deleting-destructor", console.hx(a)))
    # No vector wrapper rule has yet been attested. Such bodies stay open.
    return claims


def c_literals(text):
    """Read ordinary C string tokens, excluding comments and wide literals."""
    pattern = r'//[^\n]*|/\*.*?\*/|(?:L|u8|u|U)?"(?:[^"\\]|\\.)*"'
    for m in re.finditer(pattern, text, re.S):
        token = m[0]
        if not token.startswith('"'):
            continue
        try:
            with warnings.catch_warnings():
                warnings.simplefilter("ignore", SyntaxWarning)
                warnings.simplefilter("ignore", DeprecationWarning)
                value = ast.literal_eval(token).encode("latin-1")
        except (ValueError, SyntaxError, UnicodeEncodeError):
            continue
        if b"\0" not in value:
            yield value


def source_constants(root):
    """Unique vendor literals and numeric arrays, derived from checked-in sources."""
    literals, arrays = collections.defaultdict(set), {}
    for p in sorted((root / "Code/BF2").rglob("*")):
        if p.suffix.lower() not in (".h", ".hpp", ".c", ".cpp", ".inc", ".inl"):
            continue
        rel = str(p.relative_to(root))
        lib = source_library(rel)
        text = p.read_text(errors="replace")
        for value in c_literals(text):
            if len(value) >= 24 and sum(chr(c).isalpha() for c in value) >= 12:
                literals[value].add(lib)
        # Only full numeric initializers. Expressions, macros, casts and nested
        # structures abstain rather than being evaluated as Python or C code.
        pattern = (r"\b(?:const\s+)?(unsigned short|unsigned int|signed char|short|int|float|double)\s+"
                   r"(\w+)\s*\[[^\]]*\]\s*=\s*\{([^{}]+)\}")
        stripped = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
        for m in re.finditer(pattern, stripped):
            values = [v.strip() for v in m[3].rstrip().rstrip(",").split(",")]
            try:
                fmt = {"unsigned short": "H", "unsigned int": "I", "signed char": "b",
                       "short": "h", "int": "i", "float": "f", "double": "d"}[m[1]]
                ns = [float(v.rstrip("fF")) if fmt in "fd" else int(v.rstrip("uUlL"), 0) for v in values]
                packed = struct.pack("<" + fmt * len(ns), *ns)
            except (ValueError, OverflowError, struct.error):
                continue
            if len(packed) >= 64 and len(set(ns)) >= 8:
                arrays.setdefault(packed, set()).add(lib)
    return ({v: next(iter(ls)) for v, ls in literals.items() if len(ls) == 1 and "" not in ls},
            {v: next(iter(ls)) for v, ls in arrays.items() if len(ls) == 1 and "" not in ls})


def constant_locations(pe, values):
    locations = {}
    for value, lib in values.items():
        hits = []
        for section, va, _, raw, size in pe.sections:
            if section not in (".rdata", ".data"):
                continue
            pos = pe.data.find(value, raw, raw + size)
            while pos >= 0:
                hits.append(va + pos - raw)
                pos = pe.data.find(value, pos + 1, raw + size)
        if len(hits) == 1:
            locations[hits[0]] = (lib, hashlib.sha256(value).hexdigest())
    return locations


def libraries(pe, funcs, metadata, literals, arrays, signatures=(), ranges=None):
    claims = collections.defaultdict(set)
    for a, row in metadata.items():
        lib, ev = library_name(dict(name=row["name"], ns=row["namespace"]))
        if lib:
            claims[a].add((lib, ev, console.hx(a)))
    for a, ins in funcs.items():
        for i in ins:
            for op in i.ops:
                for token in re.findall(r"0x[0-9a-fA-F]+", op):
                    value = int(token, 16)
                    for locations, evidence in ((literals, "unique-library-string"), (arrays, "unique-constant-table")):
                        if value in locations:
                            lib, digest = locations[value]
                            claims[a].add((lib, evidence, f"{console.hx(i.address)};{console.hx(value)};sha256:{digest}"))
    for a, row in metadata.items():
        size = int(row["size"])
        ins = funcs.get(a, [])
        if size < 16 or not ins or not ranges or ranges.get(a) != [(a, size)]:
            continue
        off = pe.off(a)
        body = pe.data[off:off + size]
        if body in signatures:
            claims[a].add(("crt", "byte-identical-runtime", signatures[body]))
    # Distinct library claims at one physical function cannot choose an owner.
    return {a: sorted(cs) for a, cs in claims.items() if len({c[0] for c in cs}) == 1}


def body_ranges(path):
    result = collections.defaultdict(list)
    for r in rows(path):
        result[int(r["entry"], 16)].append((int(r["address"], 16), int(r["size"])))
    return result


def runtime_signatures(pe, metadata, ranges):
    result = {}
    for r in metadata:
        a, size = int(r["entry"], 16), int(r["size"])
        if r["name"] not in CRT_NAMES or r["thunk"] != "0" or size < 16 or ranges.get(a) != [(a, size)]:
            continue
        off = pe.off(a)
        result[pe.data[off:off + size]] = console.hx(a)
    return result


def classify(root, export=None, game=None):
    export = export or root / "out/name-map/exports"
    if not (export / "BF2exe/effects-ranges.tsv").exists():
        return []  # Synthetic source-only fixtures have no binary inputs.
    game = input_path(game, "BF2_RETAIL_GAME_DIR")
    pe = Image(game / console.CLIENT)
    verify_image(game / console.CLIENT, export / "BF2exe", console.CLIENT)
    funcs = console.instructions(export / "BF2exe/console-instructions.tsv")
    refs = collections.defaultdict(list)
    for r in rows(export / "BF2exe/effects-refs.tsv"):
        refs[int(r["function"], 16)].append((int(r["target"], 16), console.number(r["from"])))
    gen = generated(pe, funcs, refs)
    metadata = {int(r["entry"], 16): r for r in rows(export / "BF2exe/functions.tsv")}
    dedicated = export / "Bf2_w32ded"
    signatures = {}
    if (dedicated / "effects-ranges.tsv").exists():
        verify_image(game / console.DED, dedicated, console.DED)
        signatures = runtime_signatures(Image(game / console.DED), rows(dedicated / "functions.tsv"),
                                        body_ranges(dedicated / "effects-ranges.tsv"))
    literals, arrays = source_constants(root)
    lib = libraries(pe, funcs, metadata, constant_locations(pe, {v + b"\0": l for v, l in literals.items()}),
                    constant_locations(pe, arrays), signatures,
                    body_ranges(export / "BF2exe/effects-ranges.tsv"))
    reviewed_gen, reviewed_lib = reviewed_evidence(
        pe, metadata, body_ranges(export / "BF2exe/effects-ranges.tsv"))
    for address, claims in reviewed_gen.items():
        gen[address].update(claims)
    for address, claims in reviewed_lib.items():
        lib.setdefault(address, []).extend(claims)
    out = []
    for a in sorted(gen.keys() | lib.keys()):
        if a in gen:
            ev, via = min(gen[a], key=lambda c: (GENERATED.index(c[0]), c[1]))
            status, name = "generated", ""
        else:
            name, ev, via = min(lib[a], key=lambda c: (LIBRARY.index(c[1]), c[2]))
            status = "library"
        out.append(dict(zip(FIELDS, (console.CLIENT, console.hx(a), status, ev, name, via))))
    return out


def csv_text(data):
    out = io.StringIO(newline="")
    w = csv.DictWriter(out, FIELDS, lineterminator="\n")
    w.writeheader()
    w.writerows(data)
    return out.getvalue()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, default=client.REPO)
    p.add_argument("--export", type=Path, help="feature directory (default: out/name-map/exports under --root)")
    p.add_argument("--game", type=Path, help="original Windows images; defaults to $BF2_RETAIL_GAME_DIR")
    p.add_argument("--check", action="store_true")
    a = p.parse_args()
    require_input(p, a, "--game", "BF2_RETAIL_GAME_DIR")
    text = csv_text(classify(a.root, a.export, a.game))
    dest = a.root / "docs/tracks/client/classified.csv"
    if a.check:
        return 0 if client.check_text(dest, text) else 1
    dest.write_text(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
