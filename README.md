# MCLA PC Launcher (standalone)

A transparent WebView2 launcher UI for **Midnight Club: Los Angeles (PC recomp)**.

![Launcher demo](launcher-demo.gif)

The GIF shows an earlier launcher build. The current interface uses the game's PAUSE
and MODES screens as reference. Latin rows use a local Dev Gothic installation when
available, with Electrolize bundled for other systems. Latin titles use Aldrich and
Arabic uses Noto Sans Arabic Bold. The panel has a silver outer frame, dark inner layer and a
separate footer. The selected tab has a static dashed ring and a moving glow that
reverses in Arabic. Font notices are in `ui/fonts/`.

This is a **separate project** from the game (`mcla pc`). It produces `mcla_launcher.exe`,
which you copy next to `mcla.exe` in the game's `build/` directory. It never modifies
`mcla.exe`.


## LARecomp support

Put `mcla_launcher.exe` next to `larecomp.exe` and the launcher switches to LARecomp mode. It
follows LARecomp's launcher contract (`documentation/contract/` in
[mzzvxm/LARecomp](https://github.com/mzzvxm/LARecomp)): it runs `larecomp.exe --dump_settings_ui`
and `--probe_machine`, builds its tabs from `settings-ui.json` and `machine.json`, evaluates the
contract's conditions (`ui/larecomp-expr.js`, all 492 cases of `condition-tests.json` pass), saves
`larecomp.toml` atomically and keeps lines it does not know, and launches `larecomp.exe`.
Tested against LARecomp `165c40c`: 138 settings in 11 tabs, none skipped.

PLAY runs the game's own setup actions from `install-manifest.json` first (shader packs, pipeline
precache and, on a ray tracing GPU, the RT city data), each only when its `when` condition holds on
this machine, and shows their progress lines (`@shaderpack|step|...`) on a PREPARING THE GAME
screen, so the first start of the game does not stall on them. The SAVE PROFILE tab lists the saves
under `machine.json`'s `paths.user_root` and starts the game with `--user_name=<save>`; it writes the
`.profile` marker first, because the SDK renames the marked save folder to a new `user_name`.

In LARecomp mode only the launcher's own tabs (home, SETTINGS, MODS) stay next to the LARecomp
tabs. MODS lists the folders in LARecomp's mod root (`modloader`, `mods` or `models` next to
`larecomp.exe`) and switches a mod off by renaming its folder to `.disabled_<name>`, as the game's
own mod browser does. Slider values use the contract's `format` and labels expand its `{...}`
templates.

When no game files are found the way LARecomp looks for them, the first-run wizard opens. It
extracts the 12 game files from the ISO (the same measured map as the MCLA installer) or copies them
from a folder into `MCLA_Game_Files` next to `larecomp.exe`, checks the manifest's `required_files`,
and checks `default.xex` against the manifest's `xex_sha256`. A different xex is set aside as
`default.xex.rejected`, so the folder does not count as installed.

```
node tools/test_larecomp_expr.mjs <LARecomp>/documentation/contract/condition-tests.json
node tools/test_larecomp_adapter.mjs
```

## Why it exists

The old in-tree launcher was a GDI+ dialog. This one is a 650×446 CSS-layout, borderless, **transparent**
WebView2 window hosting the launcher UI from `ui/index.html`. The host is PerMonitorV2-aware and
scales its physical bounds to the foreground monitor's DPI while keeping WebView2 zoom at 1.0.
True per-pixel alpha is achieved with Win32 `WS_EX_NOREDIRECTIONBITMAP` + DirectComposition and
`ICoreWebView2Controller3::put_DefaultBackgroundColor({0,0,0,0})`.

Measured dead ends (do not re-try):

| approach | result |
|---|---|
| WinForms `TransparencyKey = magenta` | magenta renders **visible** (WebView2 child HWND ignores parent color key) |
| WPF `AllowsTransparency=True` | transparent, but WebView2 **input is dead** |
| C++ Win32 + DirectComposition (here) | **transparent + input works** — verified |

## Build

Requirements: VS BuildTools (vcvars64), LLVM `clang-cl`, WebView2 Runtime installed.

```bat
build.bat
```

Output: `out\mcla_launcher.exe` — a **single executable**. The WebView2 loader, the UI, its fonts and
the icon are embedded as resources and extracted to `%LOCALAPPDATA%\MCLA_Launcher\WebView2\` on
first run. There is no `launcher\` folder next to the game.

The installer accepts a single `.iso` file (CHOOSE ISO). It checks the ISO9660
header, manifest entry ranges, XEX signature and RPF headers before downloading
`mcla.exe` and its required DLLs from GitHub. It verifies the download hashes,
extracts the game files from `src/iso_manifest.h`, writes a clean
`cache/mcla.toml` and removes development leftovers. The game initializes its
pipeline cache during normal startup. Building the game from source on the player's
machine is not supported: HEAD cannot build without ~780 MB of untracked `.research` dependencies
plus MSVC/Windows SDK. The game directory ends up with only the launcher,
`mcla.exe`, `game_data\`, `cache\`, `dxil_cache\` and `mods\`.

The host auto-detects paths:
- `mcla.exe` — next to the exe, or `..\build\mcla.exe`
- UI — `<exe dir>\launcher\ui`, or `<repo>\tools\launcher\ui`
- `cache/mcla.toml` — `<exe dir>\cache`, or `<repo>\build\cache`

## First-run installer

The launcher does not start the game until installation is complete. On startup it checks
`cache/mcla_ready.json`. The marker is created **only** after every required item is present
and verified; deleting or changing a required file invalidates it.

Required items:

- `mcla.exe` (actual SHA-256 recorded in the marker and compared with it)
- `SDL3.dll`, `dxcompiler.dll`, `dxil.dll` (SHA-256 compared with the pinned
  `kEngineFiles` contract)
- `cache/mcla.toml` (must exist; its bytes are not part of the marker)
- `game_data\` (file count + total bytes recorded in the marker, excluding `mods\`)

A marker from an older launcher that has no DLL entries is refreshed automatically
when the actual DLLs match the pinned contract. A missing or changed DLL keeps the
install not ready, and the setup row names it. A marker that claims a DLL is present
never bypasses the actual SHA-256 check. Repeated settings writes reuse a hash only
while the file size and last-write stamp are unchanged; startup, launch and marker
writes always re-hash.

For repair, running the installer with the ISO reuses `ensureEngine`, which downloads
only files whose pinned hash does not match, then extracts. A source-folder install
copies `mcla.exe`, `SDL3.dll`, `dxcompiler.dll`, `dxil.dll` and `mcla.toml` and fails
verification if any required DLL is absent. A local development build launched
through the launcher must stage those three DLLs beside `mcla.exe`; direct engine
runs keep their repo-anchored DXC fallback.

If the marker is missing or invalid, the **PLAY** tab itself shows the setup rows — welcome,
language, source folder, CHOOSE FOLDER, CHOOSE ISO, INSTALL and CANCEL — using the same rows,
header, footer, highlight and navigation as the game menu. There is no separate SETUP tab.
The player selects one of six languages (English, العربية, Français, Español, Deutsch, Italiano);
Arabic flips the whole window to RTL. Every other tab and every settings row is shown at half
opacity and cannot be changed until installation completes. Game settings come from one source
only: `cache/mcla.toml`, created during installation. The ready marker is written only after
verification succeeds, and it signs game files only (not the launcher UI), so updating the
launcher never re-locks the game. `launchGame` refuses while the marker is invalid.

Rejected inputs are mapped to actions in `docs/BAD_INPUT_MAP.md` and logged to
`launcher_errors.log`. After installation the launcher also offers manual backup/restore of
`cache/mcla.toml.bak` and `cache/mcla.toml.bak.ini`, a GitHub release check, and double-press
confirmation for reset and restore. With a standard-mapped controller, LB/RB switch tabs,
A accepts, B goes back, and the D-pad and left stick select rows and adjust values.

After installation the launcher exposes: DISPLAY options (display mode, resolution, render scale,
FPS limit, VSync, aspect ratio, HUD scale, HDR10, gamma), GRAPHICS presets (LOW/MEDIUM/HIGH),
CONTROLS presets (WASD/XBOX/CUSTOM) with double-press reset confirmation, ADVANCED CVars grouped
by RENDER/AUDIO/ENGINE/DEBUG, a manual `cache/mcla.toml.bak` backup button, and SETTINGS for
language, text size, panel blur, animations, glow speed and window drag. These launcher-only
preferences persist in `mcla_launcher.ini [launcher]`.

Host bridge actions added for this flow: `getInstallStatus`, `chooseInstallSource`,
`runInstall`, `setInstallLanguage`, `cancelInstall`. The host answers with `loadInstallStatus`,
`setInstallSource`, `setInstallProgress`, `installFinished`.

## Import a Xenia career

Close the game, open **Tools → Import Career Save**, and choose the inner
`mc4.sav` file from Xenia's `545407F8/00000001/mc4.sav/` directory. The
preview shows the source, destination and whether a backup is needed.
After confirmation, the launcher backs up the active career into
`Launcher Backups` under the save root before replacing it. **Open Career
Saves** opens that root. To restore a valid backup, select its `mc4.sav`
through the same importer.

The importer accepts the loose Xbox 360 version 14 save. For an Xbox
container or a Xenia Manager archive, extract the inner file first.
RPCS3 saves require conversion.

`out\mcla_launcher.exe --selftest` includes a fresh-install simulation in a temporary folder:
missing marker → install → marker created → tampered file invalidates it. Exit code `0` means
the whole flow passed.

## Release package

Run `powershell -ExecutionPolicy Bypass -File tools\make_release.ps1` after `build.bat`.
It creates `out\mcla-launcher-<tag>.zip` containing only the launcher executable, its WebView2
loader, the icon and `launcher\ui\`. Game binaries and retail content are **not** included.

## Host commands (AGENT_HANDOFF.md §4)

| action | handler |
|---|---|
| `ready` | reads `cache/mcla.toml` and calls `MCLALauncherAPI.loadConfig(json)` |
| `dragWindow` | `WM_NCLBUTTONDOWN/HTCAPTION` (also top 24px strip via `WM_NCHITTEST`) |
| `launchGame` | merges CVars into `cache/mcla.toml`, writes startup keys to `mcla_launcher.ini [env]`, spawns `mcla.exe` |
| `saveConfig` | merges CVars into `cache/mcla.toml` and writes startup keys to `[env]` |
| `checkUpdate` / `openReleases` | compares GitHub release metadata with the launcher's version, or opens the releases page on request |
| `browseFiles` / `openLogs` | opens game dir / cache dir |
| `minimizeWindow` / `exitLauncher` | window control |

## Verify

See [Launcher validation](docs/LAUNCHER_VALIDATION.md) for the visual measurements,
settings round trips and update checks. See [Installer contract](docs/INSTALLER_CONTRACT_REVIEW.md)
for language, disc validation and pipeline prewarming.

1. `Start-Process out\mcla_launcher.exe`
2. `PrintWindow` capture → UI renders; desktop `ImageGrab` crop → desktop shows through.
3. Click a nav row → UI navigates (input works).
4. Keyboard: Up/Down select, Left/Right change, Enter accepts, Tab moves, Q/E switch tabs, Escape returns.
5. Keymap rows accept every key supported by the game; click again or outside to cancel capture.
6. Driving uses logical actions in the game's default `Throttle_Stick` style: `W` accelerate, `S` brake/reverse, `A/D` steer, `Space` handbrake, `LShift` nitro, `K` look back, `I` camera view, `J/L` camera. Set CONTROL STYLE to `trigger` for `Throttle_Trigger`. Raw pad keys live in the RAW CONTROLLER section and default to `U/O` plus numpad 8/2/4/6, so they cannot collide; a red KEY CONFLICT banner appears if two actions share a key.
7. Check hardware-backed settings in game on an HDR-capable display and a physical controller.

### Regression notes (2026-11-24)

- Screen entry animations can outlive the 95 ms screen swap. Their delayed highlight is now cancelled when leaving a screen, entry delays are capped, and the highlight is applied after the final row has entered. Without this, fast Q/E or tab-button navigation could leave the new screen with no selected row and appear stuck.
- The game's CVar config reader is flat. Launcher schema sections such as `mcla`, `renderer`, and `game` are UI grouping labels, not TOML tables. The host writes their keys at the top of `cache/mcla.toml`.
- Startup-only settings are mirrored to `mcla_launcher.ini [env]`: render scale, display mode, VSync, FPS cap, LOD, AO and shadows. This prevents an old launcher section or flat TOML value from silently overriding the current UI choice.
- The engine uses `mcla_fps = -1` for stock timing and `mcla_fps = 0` for uncapped timing. In both cases the launcher gives the child `MCLA_FPS_CAP=0` to defer to TOML.
- HDR10, HUD scale, window width and height, audio gain and several advanced toggles use the child environment. The engine reads keyboard and controller CVars from `cache/mcla.toml`.
- `out\mcla_launcher.exe --selftest` covers repeated writes, quote and Unicode escaping, child environment settings, keymap reset, a fresh-install simulation and engine download failure. A successful run returns `0`.

## Checking for updates

Open **Tools → Check update** to query published releases. A prerelease build can see
newer prereleases and stable builds. A stable build tracks stable releases. A compatible
release has the launcher ZIP named for its tag. The check reports when GitHub is unavailable.
**GitHub releases** opens the release page for manual download. The release packager derives
the default tag from the launcher version in `src/mcla_launcher.cpp`.
