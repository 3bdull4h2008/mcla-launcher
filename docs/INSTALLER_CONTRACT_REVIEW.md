# Launcher and installer contract review

The [LARecomp launcher contract](https://github.com/mzzvxm/LARecomp/blob/main/documentation/RUNNING.md#launcher-contract)
uses declared setup actions and a disc manifest. This launcher has its own
implementation and engine binary.

| Capability | Current implementation |
| --- | --- |
| Launcher language | The launcher stores `installLang` and passes it to the WebView UI. |
| Game language | The engine's `XGetLanguage` returns `Config::Language`, initialized to English. A player-facing engine setting is still needed before a game-language selector can affect gameplay. See `src/kernel/imports.cpp:1546` and `src/user/config.h:17` in the engine tree. |
| Verify disc layout | Before download or extraction, the launcher checks ISO9660, each manifest byte range, the `XEX2` signature and all four `RPF3` signatures. This is structural validation. Disc-wide hashes and data corruption within an entry are outside the current manifest. |
| Runtime DLL readiness | `mcla.exe` is compared with the marker hash so local development builds remain usable. `SDL3.dll`, `dxcompiler.dll` and `dxil.dll` are compared with the pinned `kEngineFiles` SHA-256 values. Old markers refresh only when the actual DLLs match; missing, changed or forged claims leave readiness false. ISO repair goes through `ensureEngine`; source-folder installs copy all three DLLs. |
| Headless shader and PSO setup | The local `mcla_pso.exe` is documented as a gameplay test build, and the engine performs PSO initialization in its renderer. The installer no longer starts the game as a substitute for a separate tool. A versioned headless action with exit status is needed to offer this setup step. See `docs/STREAMING_HITCHES.md:235` and `src/renderer/pipeline_cache.cpp:2069` in the engine tree. |

## ISO structural preflight evidence · 2026-12-02

`verifyIsoLayout()` opens the selected image read-only and checks:

- `CD001` at offset `0x8001`;
- every `kMclaIsoManifest` entry is inside the file;
- `XEX2` at the `default.xex` entry;
- `RPF3` at the start of every `.rpf` entry.

It runs before the engine download in `runInstall` and again at the start of
`extractIso`.

The scratch `out/visual/check-iso-layout.cpp` includes `src/mcla_launcher.cpp` and
builds `out/visual/check-iso-layout.exe`. It creates a sparse synthetic image and
asserts that a valid manifest passes, a truncated image is rejected as out of range,
and a wrong XEX signature is rejected with "unexpected ISO entry signature".
`out/visual/build-check-iso.bat` rebuilt it and `out/visual/check-iso-layout.exe`
returned exit `0`.

Limits: this is structural validation only. It does not hash the whole disc, verify
payload bytes after each entry signature, or prove that an entry is an intact game
file. It also does not establish a known-good ISO hash. A real ISO extraction and
update installation remain manual. No game-language selector or headless PSO/setup
action was added in this pass because the engine contracts above are still absent.

## Runtime DLL readiness evidence · 2026-12-03

Baseline: a scratch probe built from the unmodified launcher accepted a fixture
whose marker matched `mcla.exe` and `game_data` but contained no runtime DLLs:
`ready=true complete=true missing=[]`.

After: the same fixture reports
`ready=false complete=false missing=[SDL3.dll (missing), dxcompiler.dll (missing), dxil.dll (missing)]`.
`--selftest` covers valid presence, missing `SDL3.dll`, corrupt `dxcompiler.dll`,
missing `dxil.dll`, restore, a forged wrong `dxil.dll` hash that is repairable only
while the actual file matches, the cached settings-write path, and a tampered
`mcla.exe`. The isolated native fixture stages the local pinned DLLs, starts with an
old marker that has no DLL entries, and asserts that the launcher refreshes it.

The readiness check is deliberately split: `mcla.exe` remains marker-hash based, and
the three runtime DLLs use the pinned contract. Startup, launch, marker writes and
install-status queries force a full hash. Settings writes reuse a cached hash only
while the file size and last-write stamp are unchanged. A same-size, same-timestamp
change between forced checks is not detected until the next forced check.

Limits: no real download, installation, update, game launch, owner save or engine
write was performed. The native fixture copied locally present pinned files. The
pinned DLL values are the `engine-v1` contract; this does not prove that a real
retail install or an actual update download succeeds.

