# Launcher validation · 2026-12-02

## Visual reference and transparency

The retail PAUSE and MODES frames are the current visual references. Compare
them with the current Home and Display captures in `out/visual/retail-fidelity.png`.
The current launcher uses the three-tab layout, directional perspective, white
header glyphs, separate footer, bundled OFL Electrolize for Latin rows and bundled
OFL Aldrich for Latin titles. A locally installed Dev Gothic is preferred for Latin
rows. Arabic keeps Noto Sans Arabic Bold. `launcher-demo.gif` records the earlier
interface.

The PAUSE and MODES reference crops are opaque RGB frames from the published
RPCS3 recording. The values below are medians from selected regions of the
sharpened screenshots. The visible colors include the video and its
background. Recovering the game's alpha would require the matching scene
background, the original UI layer, or equivalent captures over known
backgrounds.

| Visible sample | PAUSE at 1.6 s | MODES at 2.2 s |
| --- | --- | --- |
| Yellow title | `#c7c32f` | `#cdbe2f` |
| Cyan selected text | `#2aa7ac` | `#2e9590` |
| Unselected row text | `#d2cece` | `#a3a1a3` |
| Dark panel | `#111111` | `#0f0f0f` |
| Silver outline | `#928f8c` | `#93908e` |

In the actual WebView2 capture at 150% DPI, samples from the same frame gave
alpha `0/255` outside the window, `161/255` on the bezel fill, `252/255`
in the inner panel and `247/255` in the footer. The bezel transmits about
37% of the background, the panel about 1%, and the footer about 3%.
Outline edge pixels vary with antialiasing. The isolated WebView capture is
`out/visual/webview-display-alpha.png`.

The font comparison in `out/visual/pause-font-arrow-motion.png` displays the same
three words in the retail capture and a controlled launcher capture. Latin rows use
bundled Electrolize unless a Dev Gothic installation is present; titles use Aldrich;
Arabic keeps its own metrics. The downloaded Dev Gothic specimen has `fsType 2` and is
not bundled. The original font file has not been identified or hash-verified, so this
is a visible approximation, not an exact typeface claim. An angular sweep sampled
from 21 consecutive reference frames gave an approximate 450 ms period at 60 fps.
The launcher runs the traveling highlight at that period by default and masks it to
the fixed dash pattern. The browser check verified a stationary ring, moving glow,
RTL reversal, immediate selection on the new tab, and disabled motion through both
the launcher toggle and reduced-motion preference.

## Typography, marker and opener pass · 2026-12-02

The latest opener edit uses keyframes at 15%, 36% and 62% of a 430 ms linear
animation. The controlled capture pauses `mclaMenuOpen` and records the projected
left edge and opacity:

| Time | Keyframe | Left edge | Opacity |
| --- | --- | --- | --- |
| 0 ms | 0% | -118.55 px | 0.000 |
| 65 ms | 15% | -88.43 px | 0.442 |
| 155 ms | 36% | -63.00 px | 0.880 |
| 267 ms | 62% | -15.36 px | 1.000 |
| 430 ms | 100% | 9.13 px | 1.000 |

The selection marker was reduced from 21 x 22 px to 17 x 14 px after normalizing the
reference and launcher to the same visible selection-bar width (1260 px → 760 px and
529 px → 760 px). The selected-text offset was reduced from 24 px to 20 px. The
normalized marker is 21.6 x 20.1 px against the reference's 22.3 x 19.9 px; the
"CONTINUE" glyph box is 204.0 x 34.5 px against 200.3 x 34.4 px. The comparison is
`out/visual/pause-selection-normalized.png`; the launcher capture is
`out/visual/pause-same-copy-fresh.png`. Marker height divided by text height is
0.58 in both. The launcher selection bar remains taller relative to its width
(56.0 normalized px versus 43.4 px); that is a row-layout difference, not a type or
marker size difference, and was left unchanged in this pass. Stroke weight was not
changed because the reference is an upscaled, sharpened video composite and a small
weight difference cannot be separated reliably from its sharpening. Tab exit is 183 ms
and entry is 250 ms. Fresh captures are `out/visual/pause-same-copy-fresh.png` and
`out/visual/fresh-open-{0,65,155,267,430}.png`; the measured values are in
`out/visual/pause-opener-metrics.json`. The composite is
`out/visual/pause-font-arrow-motion.png`.

Commands run for this pass:

- `build.bat` — built `out/mcla_launcher.exe`.
- `out/mcla_launcher.exe --selftest` — exit `0`.
- Extracted both inline script blocks through `vm.Script`; no syntax errors.
- Embedded `MCLA_DEFAULT_SCHEMA` deep-equals `ui/launcher.schema.json`.
- `node out/visual/geometry-motion.cjs` — pass, including the guard that Electrolize/Aldrich
  are registered while Dev Gothic ships nowhere, keyframe offsets
  `[0, 0.15, 0.36, 0.62, 1]`, 430 ms linear duration, 17 x 14 px marker/gradient,
  20 px offset, RTL and reduced motion.
- `python out/visual/normalize-selection-evidence.py` — wrote
  `out/visual/pause-selection-normalized.png` with both rows scaled to a 760 px selection bar.
- `node out/visual/smoke.cjs` — pass, 206 setting values plus input, preferences,
  release fixtures and live metadata.
- Isolated `out/visual/native.ps1` — pass under PowerShell 7.6.9. Windows PowerShell
  5.1 in this environment does not expose `Get-FileHash` or `Start-Process -Environment`,
  so the same script cannot run there unmodified.
- `out/visual/build-check-iso.bat` + `out/visual/check-iso-layout.exe` — pass:
  valid sparse layout, truncated image rejected as out of range, wrong XEX signature
  rejected.

Limitations: the captures use a stubbed WebView bridge and synthetic fixtures. No
real `mcla.exe`, retail disc, user save or gameplay session was used. The retail
frames are opaque RGB video composites, so the comparison cannot recover the game's
alpha or pixels behind the panel. The ISO check is structural only and does not
establish a disc-wide hash or payload integrity.

## Settings, keyboard and controllers

- The shared catalog passed `python tools/gen_settings_contract.py --check`
  from the engine tree. The inline launcher schema matches the JSON catalog.
- 206 settings cases passed from UI representation through resolved payload.
  Of these, 171 passed the native writer and the engine's actual
  `CVarSystem::LoadConfig` and quoted-value normalization. The other 35
  passed the native writer and generated child environment checks.
- The actual WebView2 fixture verified settings persistence, language, UI
  preferences, all-key reset round trip for a changed binding, and backup
  and restore of an HDR startup setting. Browser tests covered key capture,
  six languages, RTL, and standard-mapped gamepad navigation with an injected
  Gamepad API device.
- The engine consumes TOML in `src/common/cvar.h:157` and normalizes quoted
  values in `src/app.cpp:155` and `src/app.cpp:538`. FPS uses the contract at
  `src/hooks/frame_timing_ports.cpp:50`. Gamepad dead zones, vibration and
  raw binding precedence are implemented in `src/kernel/xam.cpp:766`,
  `:1009`, `:1245` and `:2085`. HDR, aspect and audio gain are consumed in
  `src/d3d12_backend.cpp:1463`, `:318` and `src/apu/audio.cpp:111`.
- Manual gameplay coverage remains for both driving styles, physical
  controller mappings and rumble, HDR output, and the visible or audible
  effects of graphics, display and audio settings.

## GitHub and installation failures

- The live release list returned `v1.0.0-rc1` and its launcher ZIP. The native
  WebView2 check reported up to date. Browser fixtures covered a higher
  release, missing ZIP, empty list, malformed JSON, HTTP 403 and offline.
- The four pinned `engine-v1` SHA-256 values matched GitHub asset metadata.
  The native self-test injected download failure and a mismatched hash,
  checked that the existing engine was intact, and checked that its staged
  file was removed. A real ISO extraction and update installation remain
  manual.

## Career save import

- The engine chooses the Windows Documents known folder and falls back to
  the executable's `content/saves` directory. The save package is a directory
  with the career file inside it, `00000001/mc4.sav/mc4.sav`. The engine
  resolves these paths in `src/kernel/xam.cpp:242`, `:258`, `:512`
  and `src/kernel/imports.cpp:674`.
- The launcher validates the loose big-endian Xbox 360 version 14 save and its
  nine expected sections. It previews the source, destination and backup
  action before writing. It checks for a running game, a pending engine
  recovery, and changes to the destination since preview. Existing bytes are
  backed up under `Launcher Backups` before replacement.
- The expanded native `--selftest` verified preview without a destination
  write, a new career import, a byte-for-byte backup on replacement, and
  rejection of stale previews, truncated data, extra data and a synthetic
  PlayStation version 15 file. These tests used an isolated directory and
  synthetic saves. The browser test verified that the Tools row dispatches
  the native import action.
- A decrypted RPCS3 `RAGE.SAV` uses a different platform version. Protected
  PS3 exports also have `PARAM.PFD`. The candidate public PS3 sample download
  returned HTTP 403, so no real sample was inspected or loaded. Conversion
  and gameplay validation remain open.

See [the proposed career slot contract](CAREER_SLOTS_CONTRACT.md) for the
engine support needed to switch between isolated careers.

Format references are [the Rusty MCLA container notes](https://github.com/holdmysocks/rusty-mcla/blob/main/mcla-rs/crates/savedecode/src/container.rs),
[the PS3 save notes](https://github.com/holdmysocks/rusty-mcla/blob/main/mcla-rs/crates/savedecode/src/ps3.rs),
and [the LARecomp importer](https://github.com/mzzvxm/LARecomp/blob/main/src/saveporter/larecomp_save_porter.cpp).

## Runtime DLL readiness · 2026-12-03

Baseline reproduced with `out/visual/check-readiness.cpp` against the unmodified
launcher: an isolated game directory had a marker matching `mcla.exe` and
`game_data`, but no `SDL3.dll`, `dxcompiler.dll` or `dxil.dll`. The probe printed
`ready=true complete=true missing=[]`, confirming the gap.

After the change, the same probe prints
`ready=false complete=false missing=[SDL3.dll (missing), dxcompiler.dll (missing), dxil.dll (missing)]`.
The probe is built by `out/visual/build-check-readiness.bat`. The pre-change run used
`--expect-valid`; the post-change run used `--expect-invalid` and checked the three
reported DLLs.

Behavior:

- `mcla.exe` stays marker-hash based, so a local development build is not forced
  to match the release binary hash.
- `SDL3.dll`, `dxcompiler.dll` and `dxil.dll` are hashed and compared with the pinned
  `kEngineFiles` SHA-256 contract.
- An old marker without DLL entries is refreshed only when the actual DLLs match the
  pinned contract. A missing or changed DLL leaves readiness false and names the file
  in `missing`.
- A forged marker never grants readiness by itself. A wrong marker DLL hash is
  repairable only when the actual file still matches; a forged claim over a missing or
  corrupt file stays invalid.
- New markers record the three DLL hashes. The marker version is unchanged, so old
  markers use the refresh path instead of a reinstall.
- ISO repair reuses `ensureEngine`, which downloads only files whose pinned hash does
  not match. Source-folder installs validate the effective source or retained destination
  DLLs against the pinned contract before any destination write, so a corrupt candidate
  leaves the existing install and marker untouched; a same-directory source skips copying.
- Startup, launch, marker writes and install-status queries force a full re-hash.
  Repeated settings writes reuse a hash only while the file size and last-write stamp
  are unchanged. A same-size, same-timestamp content change between forced checks can
  be missed until the next forced check.
- A development build launched through the launcher must stage the three DLLs beside
  `mcla.exe`. Direct engine runs keep the repo-anchored DXC fallback; no engine file
  was edited.

Automated coverage in `--selftest` uses fixture hashes and covers valid presence,
missing `SDL3.dll`, corrupt `dxcompiler.dll`, missing `dxil.dll`, restore after each,
a forged wrong `dxil.dll` marker hash that is repaired only because the file matches,
the cached settings-write path, and a tampered `mcla.exe`. The run returned `0`.

The isolated native fixture copies the local real pinned DLLs into
`out/visual/native` (read-only source paths), writes an old-style marker without DLL
entries, and `out/visual/native.cjs` asserts that the launcher refreshed the marker
with all three hashes before the WebView checks. It passed with exit `0` under
PowerShell 7.6.9.

Limits: no real download, installation, update, game launch, owner save or engine
write was performed. The native fixture uses the locally present pinned files. The
check does not compare `mcla.exe` to the release hash by design.

## Build

`build.bat` rebuilt `out/mcla_launcher.exe`. A fresh `out/mcla_launcher.exe --selftest`
returned `0`, including the runtime DLL readiness regressions. Inline script compilation,
embedded/external schema parity, `out/visual/geometry-motion.cjs`, `out/visual/smoke.cjs`,
the isolated WebView2 run and the scratch ISO preflight all passed. The 17 x 14 px marker
and 20 px offset were rebuilt and retested after the normalized comparison. All engine
files served as read-only references. This pass did not commit, push, publish, run the
game, or touch a real disc or user save.
