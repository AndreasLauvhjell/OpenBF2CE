# Reconstruction progress

This page is generated from the function ledgers, client source-body table and original binary inventory by `python3 tools/tracks/progress.py`. These are inventories, not proof of equivalent behaviour or working gameplay.

## Original binary inventory

Recovered means a source body exists and is tied to the original function, or a client function is accepted through its dedicated-server twin as detailed below. Deliberate replacements are shown separately. Neither count establishes that a body was compared or tested. Compiler-emitted functions, library code, jump stubs, stops, inventory artifacts and open rows are separate categories. Counts are inventory rows, not a percentage of the game.

| Image | Platform | Inventory rows | Recovered body | Deliberate replacement | Compiler-emitted (generated) | Library | Jump stubs (skip) | Stops | Inventory artifacts | Open | Tied / untied | Client review verdicts |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| bf2 | Linux ia-32 | 48,733 | 37,953 | 102 | 4,428 | 3,088 | 3,141 | 21 | 0 | 0 | — | — |
| libaidll.so | Linux ia-32 | 12,170 | 10,949 | 0 | 0 | 1,209 | 0 | 0 | 0 | 12 | — | — |
| BF2.exe | Windows ia-32 | 39,197 | 19,628 | 229 | 10,230 | 3,629 | 0 | 5 | 221 | 5,255 | 33,942 / 5,255 | none: 15,486; todo: 17,628; present: 4,399; gap: 710; deliberate: 29; cannot-tell: 258; client-tu: 49; skipped: 638 |
| RendDX9.dll | Windows ia-32 | 9,762 | 5,680 | 89 | 1,346 | 1,938 | 76 | 3 | 0 | 630 | — | — |
| SwiffPlayer.dll | Windows ia-32 | 2,168 | 1,940 | 85 | 0 | 0 | 0 | 3 | 0 | 140 | — | — |
| BF2Audio.dll | Windows ia-32 | 1,732 | 419 | 4 | 174 | 855 | 144 | 0 | 0 | 136 | — | — |
| BF2VoipServer.dll | Windows ia-32 | 1,222 | 287 | 4 | 405 | 222 | 71 | 2 | 0 | 231 | — | — |
| BF2VoipServer.exe | Windows ia-32 | 1,370 | 197 | 2 | 453 | 274 | 82 | 0 | 0 | 362 | — | — |
| TextureAtlasBuilder.dll | Windows ia-32 | 214 | 61 | 0 | 27 | 103 | 18 | 0 | 0 | 5 | — | — |
| Memory.dll | Windows ia-32 | 157 | 90 | 0 | 11 | 38 | 17 | 0 | 0 | 1 | — | — |
| BF2ServerLauncher.exe | Windows ia-32 | 6,882 | 0 | 0 | 1,720 | 130 | 443 | 0 | 0 | 4,589 | — | — |

BF2.exe body figures come from the separate [source-body table](tracks/client/bodies.csv) and [its evidence and conflict summary](tracks/client/bodies-summary.md). The [class-slot remainder](tracks/client/class-slots-summary.md) accounts for untied same-as-server functions still present in class tables. Tied includes body, stop, compiler, library and inventory-artifact classifications; it does not mean recovered body. `review` evidence uses recorded present/deliberate verdicts separately from mechanical binary ties; its counts are in the body summary. A tied server symbol establishes the available source body, not coverage of all client-specific behaviour.

| Client recovery evidence | Functions | Retail bytes |
| --- | --- | --- |
| Direct source ties | 14,671 | 2,200,870 |
| Recorded source reviews (review) | 368 | 156,147 |
| server-twin | 4,480 | 276,606 |
| compiler-variant-twin | 109 | 6,945 |
| Recovered total | 19,628 | 2,640,568 |

`server-twin` is the same code as the paired `bf2_w32ded.exe` function, counted as recovered through the dedicated server (owner decision 2026-11-29). The tie to a particular Linux function is not established per row. Verified flow can also establish a complete masked-equal twin for ledger `minor` or `diff` rows. The separate `compiler-variant-twin` route permits only proved dedicated /GS code, EBP frame/stack-slot changes and alignment instructions (owner decision 2026-12-03). It requires memoised same-route callee comparison including ledger `same` pairs, equal import modules/names and proved relocated operands. All existing source evidence wins. The [body summary](tracks/client/bodies-summary.md#server-twins) explains the imported comparison's unspecified basis and reports the optional masked-byte image recheck. Direct source ties and recorded reviews remain separate from this server route.

Open rows of the small Windows binaries mostly mean **not tied to source yet**; they have not been shown to lack implementations. `skip` is the ledger's existing stub/skip classification; older ledgers also put some CRT or compiler helpers there. For RendDX9.dll, the top table also counts `todo` attribution classes `stl` and `crt` as Library and `compiler` as Compiler-emitted; Open contains the remaining classes. The renderer ledger itself is unchanged. Other images' `generated` column counts only explicit generated statuses. Bot AI `skip-lib` counts as library; `skip-debug` remains open. Subset ledgers are excluded from this table's image totals.

Other original builds and files (from [binaries.csv](tracks/binaries.csv)):

| Image | Platform | Scope | Twin of | Note |
| --- | --- | --- | --- | --- |
| BF2Editor.exe | Windows ia-32 editor | not measured |  | Editor program; function lists not made yet. |
| EditorRendDX9.dll | Windows ia-32 editor | not measured |  | Editor renderer library; function lists not made yet. |
| Other editor libraries | Windows ia-32 editor | not measured |  | Editor libraries; function lists not made yet. |
| Bf2_w32ded.exe | Windows ia-32 | twin | bf2; BF2.exe | Dedicated server build of shared engine code. |
| AIDLL.dll | Windows ia-32 | twin | libaidll.so | Client AI build. |
| AIDLL_w32ded.dll | Windows ia-32 | twin | libaidll.so | Dedicated AI build. |
| BF2VoipServer_w32ded.dll | Windows ia-32 | twin | BF2VoipServer.dll | Dedicated voice server library build. |
| BF2VoipServer_w32ded.exe | Windows ia-32 | twin | BF2VoipServer.exe | Dedicated voice server program build. |
| Memory_w32ded.dll | Windows ia-32 | twin | Memory.dll | Dedicated memory library build. |
| RendDX9x2.dll | Windows ia-32 | twin | RendDX9.dll | Alternate renderer build. |
| bf2 | Linux amd-64 | twin | bf2 (Linux ia-32) | 64-bit dedicated server build. |
| libaidll.so | Linux amd-64 | twin | libaidll.so (Linux ia-32) | 64-bit AI library build. |
| libdice_py.so | Linux amd-64 | twin | libdice_py.so (Linux ia-32) | 64-bit Python interpreter build. |
| libdice_py.so | Linux ia-32 | library |  | Python 2.3 interpreter. |
| dice_py.dll | Windows ia-32 | library |  | Python 2.3 interpreter. |
| BF2OpenAL.dll | Windows ia-32 | library |  | OpenAL audio runtime. |
| binkw32.dll | Windows ia-32 | library |  | Bink video and audio runtime. |
| d3dx9_24.dll | Windows ia-32 | library |  | DirectX 9 D3DX helper runtime version 24. |
| d3dx9_25.dll | Windows ia-32 | library |  | DirectX 9 D3DX helper runtime version 25. |
| zlib122.dll | Windows ia-32 | library |  | zlib 1.2.2 compression library. |
| MFC71.dll | Windows ia-32 | library |  | Microsoft Foundation Classes 7.1 runtime. |
| mfc70.dll | Windows ia-32 | library |  | Microsoft Foundation Classes 7.0 runtime. |
| msvc*.dll | Windows ia-32 | library |  | Microsoft Visual C and C++ runtime libraries. |
| dbghelp.dll | Windows ia-32 | library |  | Microsoft debugging and symbol helper library. |
| vtuneapi.dll | Windows ia-32 | library |  | Intel VTune profiling API library. |
| ihdl.dll | Windows ia-32 | library |  | Novint HDAL haptic device runtime. |
| PunkBuster files | Windows and Linux | library |  | PunkBuster anti-cheat client and server components (pbcl/pbsv and associated files). |
| PCRegExp.dll | Windows ia-32 | none |  | Small helper library; not measured. |
| FireWallDLL.dll | Windows ia-32 | none |  | Small helper library; not measured. |
| CoreDLL.dll | Windows ia-32 | none |  | Small helper library; not measured. |
| NovintHFX.dll | Windows ia-32 | none |  | Small Novint haptic effects helper library; not measured. |
| SD04xx.dll | Windows ia-32 | none |  | Language resources only; no code. |
| SD08xx.dll | Windows ia-32 | none |  | Language resources only; no code. |
| BF2VoiceSetup.exe | Windows ia-32 | none |  | Voice setup program; not part of the project. |

## Ledger summary

| Part | Retail image | Functions | Functions with a source body | Deliberate replacements | Stops | Library or compiler code | Open functions | Open share of retail bytes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Bot AI | libaidll.so | 12,170 | 10,949 | 0 | 0 | 1,209 | 12 | 0.2% |
| Renderer | RendDX9.dll | 9,762 | 5,680 | 89 | 3 | 76 | 3,914 | 25.8% |
| Menu player | SwiffPlayer.dll | 2,168 | 1,940 | 85 | 3 | 0 | 140 | 1.0% |
| Server network, files, console | bf2 | 1,882 | 1,679 | 36 | 0 | 0 | 167 | 2.0% |
| Client program | BF2.exe | 39,197 | 19,628 | 229 | 5 | 2,671 | 19,234 | 44.1% |

Key (the ledgers' own words):

- Bot AI: source body = `done`; stops = `stop`; library/compiler = `skip-lib`; open = `todo` + `skip-debug` (debug-drawing code set aside).
- Renderer and server: source body = `done`; deliberate replacements = `chosen`; stops = `stop`; library/compiler = `skip`; open = `todo`.
- Menu player: source body = `done`; deliberate replacements = `chosen`; stops = `stop`; open = `todo` + `unattributed` (no established attribution). No separate library/compiler status exists.
- Client: source body, deliberate replacement and stop columns use the separate body table. Library/compiler here retains kind `lib`; open review work = `todo` + `gap` + `cannot-tell` + `skipped`. These review categories can overlap the body columns; use the image inventory above for disjoint body counts. `present` and `client-tu` do not establish a source-body tie.

Open counts exclude the separate stop column in the first four ledgers. Library/compiler counts also include explicit `library` and `generated` statuses, not renderer attribution classes. Bytes are the sum of retail function sizes, not unique image coverage; zero-size functions still count as rows.

The renderer row counts only RendDX9.dll; its BF2.exe rows overlap the client ledger and are excluded.

Recorded ledger revisions (generation hashes, not a claim of current-source coverage):

| Part | Recorded revision |
| --- | --- |
| Bot AI | `670bf278` |
| Renderer | `670bf278` |
| Menu player | unknown |
| Server network, files, console | `670bf278` |
| Client program | `20324b95`, `e976b82b` |

## Renderer open rows by attribution

Only current RendDX9.dll `todo` rows are joined to the attribution table by address. Attribution does not change their ledger status.

| Attribution class | Open rows | Retail bytes |
| --- | --- | --- |
| cited | 0 | 0 |
| matched | 5 | 1,151 |
| inlined | 0 | 0 |
| stl | 1,933 | 255,565 |
| crt | 5 | 362 |
| compiler | 1,346 | 27,008 |
| editor | 0 | 0 |
| missing | 625 | 148,730 |
| No attribution class | 0 | 0 |
| Total | 3,914 | 432,816 |

`missing` means unexplained so far; it has not been shown to be unwritten code.

## Client program

Review commit(s): `20324b95`, `e976b82b`. Verdicts describe source at each row's `commit` value; later fixes are not reflected yet. `none` and `todo` carry no review commit. The comparison pairs BF2.exe with bf2_w32ded.exe; Linux names supply symbols where known.

| Review group | Functions | Retail bytes |
| --- | --- | --- |
| Nothing client-specific to review | 15,486 | 1,661,774 |
| Compared one by one | 5,396 | 1,027,619 |
| Left out after a sample | 638 | 101,623 |
| Not reviewed yet | 17,628 | 1,709,557 |
| Client-only file taken as covered | 49 | 45,267 |
| Total | 39,197 | 4,545,840 |

The client-only-file group (`client-tu`) was taken as covered without individual comparison; it is shown separately so every row belongs to exactly one group.

Verdicts of rows compared one by one:

| Status | Meaning | Functions | Retail bytes |
| --- | --- | --- | --- |
| present | The source has the client behaviour. | 4,399 | 813,131 |
| gap | Client behaviour is missing or different in the source. | 710 | 133,664 |
| deliberate | The source differs on purpose, with a citation in the review. | 29 | 19,938 |
| cannot-tell | The comparison could not establish a verdict. | 258 | 60,886 |
| Total | Compared one by one | 5,396 | 1,027,619 |

Kind by status for all client rows. Each cell is functions / retail bytes; the [client ledger summary](tracks/client/ledger-summary.md) defines every kind and status.

| kind | none | todo | present | gap | deliberate | cannot-tell | client-tu | skipped | Total |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| same | 12,816 / 1,603,222 | 23 / 670 | 13 / 3,904 | 1 / 33 | 0 / 0 | 3 / 3,886 | 0 / 0 | 30 / 6,789 | 12,886 / 1,618,504 |
| layout | 1 / 180 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 1 / 180 |
| minor | 0 / 0 | 0 / 0 | 210 / 76,181 | 1 / 31 | 0 / 0 | 3 / 442 | 0 / 0 | 111 / 11,563 | 325 / 88,217 |
| diff | 0 / 0 | 0 / 0 | 4,037 / 704,050 | 695 / 121,936 | 28 / 19,857 | 142 / 55,744 | 0 / 0 | 496 / 83,250 | 5,398 / 984,837 |
| stub | 0 / 0 | 0 / 0 | 21 / 4,195 | 6 / 2,523 | 0 / 0 | 1 / 132 | 0 / 0 | 0 / 0 | 28 / 6,850 |
| ded-extra | 0 / 0 | 0 / 0 | 5 / 62 | 1 / 91 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 6 / 153 |
| lib | 2,669 / 58,372 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 1 / 21 | 0 / 0 | 1 / 21 | 2,671 / 58,414 |
| unmatched | 0 / 0 | 17,605 / 1,708,887 | 113 / 24,739 | 6 / 9,050 | 1 / 81 | 108 / 661 | 49 / 45,267 | 0 / 0 | 17,882 / 1,788,685 |
| Total | 15,486 / 1,661,774 | 17,628 / 1,709,557 | 4,399 / 813,131 | 710 / 133,664 | 29 / 19,938 | 258 / 60,886 | 49 / 45,267 | 638 / 101,623 | 39,197 / 4,545,840 |

`unmatched` means no dedicated-server counterpart was found; it does not prove the function is client-only.

`skipped` means left out after a sample of its group; those rows were not individually verified.

## Declared holes

These are source marker findings from the committed [marker table](tracks/markers.csv), not additional retail functions to add to the ledgers. Findings can overlap ledger rows or describe the same function more than once. The scan does not evaluate conditions; a conditional stop is still counted. The table is a saved scan, not a scan run by `--check`.

| Marker kind | Findings | Meaning |
| --- | --- | --- |
| abort | 87 | A definition or namespace-scope macro that stops at a live frontier. |
| free | 27 | A frontier comment attached to no function (for example a field or file header). |
| decl | 28 | A frontier-tagged declaration with a matching non-stopping definition in the scanned files. |
| partial | 13 | A non-stopping definition with a frontier comment inside its body; execution continues past a documented gap. |
| stale | 0 | A frontier-tagged definition with neither a stop nor frontier text in its body; it may be a stale tag, a cross-reference or a silent partial body. |
| seam | 0 | A definition calling a report-and-continue seam helper. |
| Total | 155 | Source marker findings |

| Directory under Code/BF2 | Findings |
| --- | --- |
| Animation | 13 |
| Core | 7 |
| Game | 87 |
| IO | 4 |
| Menu | 11 |
| Physics | 12 |
| Scene | 20 |
| Sound | 1 |
| Total | 155 |

## Not measured yet

The editor program and its libraries have no function lists or ledgers yet. They remain listed as not measured in the original binary inventory.

## How these numbers are produced

The page and its check read only committed tables and recorded revision lines. Regenerating the original function ledgers needs the inputs below. Retail images and local binary-analysis exports are not included in the repository.

| Part | Ledger command | Inputs needed to regenerate the ledger |
| --- | --- | --- |
| Whole Linux server | `python3 tools/tracks/bf2_ledger.py --binary RETAIL_BF2` | Symbolized retail Linux ia-32 bf2 and source; objdump, c++filt and git. Includes the srv subset. |
| Small Windows binaries | `python3 tools/tracks/pe_ledger.py --help` | Retail PE images, Ghidra function/range exports and extra-function tables; source and git. Tracks: audio, voip, atlas, memory, launcher. |
| Bot AI | `python3 tools/ai-reconstruct/build_ledger.py --binary RETAIL_LIBAIDLL` | Symbolized retail Linux ia-32 libaidll.so, source/manifests, console bindings; objdump, c++filt and git. |
| Renderer | `python3 tools/tracks/rend_ledger.py --export out/rend-ghidra` | Ghidra function exports from retail RendDX9.dll and BF2.exe, source; git. Attribution is a separate committed input (tools/tracks/attrib/). |
| Menu player | `python3 tools/tracks/swf_align.py --export SWF_EXPORT --history GAMESWF_HISTORY --binary RETAIL_SWIFFPLAYER`, then `python3 tools/tracks/swf_ledger.py` | Retail SwiffPlayer.dll, its Ghidra exports, gameswf svn-r586 and tu-testbed rel-2004-05-12 checkouts, source; objdump. The second command needs out/swf-align tables/provenance plus committed completion overrides. The ledger CSV alone cannot regenerate its summary. |
| Server network, files, console | `python3 tools/tracks/srv_ledger.py --binary RETAIL_BF2` | Symbolized retail Linux ia-32 bf2 and source; objdump, c++filt and git. |
| Client program | `python3 tools/tracks/client_ledger.py --import TABLE.tsv --reviewed COMMIT` | Quoted client review TSV and its reviewed source commit. That working table is not published; producing reviews requires retail BF2.exe and bf2_w32ded.exe comparisons. The public CSV suffices for validation and its summary. |

Uppercase command arguments are placeholders for locally supplied inputs.

Refresh the declared-hole table explicitly (the source scan is slower):

```sh
python3 tools/tracks/progress.py --refresh-markers
```

This runs `tools/tracks/marker_check.py` over `Code/BF2/Game`, `Code/BF2/Menu`, `Code/BF2/Core`, `Code/BF2/Scene`, `Code/BF2/Physics`, `Code/BF2/Sound`, `Code/BF2/Animation`, `Code/BF2/IO`.

Regenerate and check the page and client ledger summary from the saved tables, without retail images or network access:

```sh
python3 tools/tracks/client_ledger.py
python3 tools/tracks/progress.py
python3 tools/tracks/client_ledger.py --check
python3 tools/tracks/progress.py --check
```

Regenerating image-checked client bodies additionally needs `BF2_RETAIL_GAME_DIR` and the primary range exports. Follow the [body summary's full chain](tracks/client/bodies-summary.md#server-twins), using `client_bodies.py --verify-server-twins` for generation and `client_bodies.py --verify-server-twins --check` for checking. Omitting the flag reuses saved operand proofs only when their comparison inputs are unchanged. The body check repeats the source scan and, with the flag, the masked-byte image comparison.

`progress.py --check` also checks each measured image's expected function count against `binaries.csv`, duplicate addresses within and across ledgers, subset membership (`srv` within `bf2`; executable `rend` rows within `client`) and known statuses. This verifies coverage of the saved function lists, not whether binary analysis found every executable entry point. The checks do not compare source with retail instructions, update review verdicts, refresh source markers, or test a build or gameplay.
