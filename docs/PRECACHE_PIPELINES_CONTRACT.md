# Pipeline precache integration · 2026-12-11

## Existing launcher processes (audit)

The launcher host starts child processes in exactly these places:

| Path | Child | Visible window | Bound |
| --- | --- | --- | --- |
| `dumpCVars()` at startup | `mcla.exe` with `MCLA_DUMP_CVARS` | No (`CREATE_NO_WINDOW`) | 10 s, then terminate |
| `launchGame()` | `mcla.exe` | No by default; console only when `MCLA_DEBUG_CONSOLE=1` | None (game lifetime) |
| `ensureEngine()` | download helper only; no engine process | n/a | n/a |
| `extractIso()` / `runInstall()` | no child process | n/a | n/a |
| Career import | no child process; file copy | n/a | n/a |

There is no existing pipeline-precache path, and no existing code that probes an
engine flag by launching the engine. Network access is limited to the existing
engine download, update check and release link; this change adds none.

## Action surface

A single explicit row is added to the existing **MORE** tab (`files`):

- key `precache_pipelines`
- label `PRECACHE PIPELINES`
- action `precachePipelines`
- default value `HEADLESS REPLAY`

The row uses the existing action-row markup and `cycle-val` styling. The UI
dispatches the existing `MCLAHostBridge`/`chrome.webview` envelope, so no new
transport is introduced. The host answers asynchronously through
`MCLALauncherAPI.setPrecacheStatus({state, launched, exitCode, detail})`, which
updates that row and shows the normal toast. The row also survives tab switches
because the status is held in `window.__mclaPrecacheStatus`.

`ui/launcher.schema.json` and the embedded `MCLA_DEFAULT_SCHEMA` are kept
byte-identical through the existing parity pattern.

## Trust and capability gate

The action is gated like the other installed-game actions:

1. The normal action guard requires `checkInstall(...).markerValid`, so the
   engine and pinned runtime DLLs must belong to a recognised install.
2. The engine path is `g_gameDir\mcla.exe`.
3. Before any process is created, `engineSupportsPrecache()` reads the engine
   binary in bounded chunks (512 MiB cap) and requires two literals, as ASCII or
   UTF-16LE:
   - `--precache-pipelines`
   - `MCLA-PSO-PRECACHE-CLI-v1` (the engine's versioned CLI contract marker)

This is a read-only capability contract. A legacy engine without both literals
is reported as `unsupported` and is **never started**, so it cannot fall through
into a normal gameplay probe. No version-resource assumption is made; builds that
advertise the contract through either string encoding pass. A binary that only
mentions the flag (for example in help text) but lacks the versioned marker is
rejected. No companion executable or manifest is required.

## Headless run

`runEngineHeadless()` uses the same environment builder as Play:

- executable: installed `mcla.exe`
- command line: `"<gameDir>\mcla.exe" --precache-pipelines` (the engine's own
  contract says the flag must be the only argument)
- working directory: the game directory
- environment: `buildChildEnv()` (normal `MCLA_*` launch environment)
- flags: `CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW`
- `STARTF_USESHOWWINDOW` / `SW_HIDE`
- bounded wait: 10 minutes; on timeout the child is terminated and the result
  is reported as `timeout`

The wait runs on a detached worker thread. The completed report is handed to
the UI thread through `WM_APP_PRECACHE_DONE` and a mutex-protected one-slot
hand-off; no WebView call is made from the worker. Re-entry is prevented by an
atomic `g_precacheRunning` flag, so a second click reports `busy` instead of
starting a second engine.

## Status mapping

| Engine result | UI state | Row text |
| --- | --- | --- |
| exit `0` | `done` | `DONE - EXIT 0` |
| exit `4` | `incomplete` | `INCOMPLETE - EXIT 4` |
| bounded wait expired | `timeout` | `TIMED OUT` |
| no flag in binary | `unsupported` | `FLAG NOT SUPPORTED` |
| `mcla.exe` absent | `missing` | `MCLA.EXE MISSING` |
| already running | `busy` | `ALREADY RUNNING` |
| spawn failure or other code | `failed` | `FAILED - EXIT <n>` |

Exit `0` means the driver replay completed; exit `4` means incomplete or no
verified records. Both are surfaced without treating the launcher as broken.

## Independence from Play and first-run install

- `launchGame()` is unchanged. The precache row is optional and has no effect on
  Play gating, settings writes, installer flow or the ready marker.
- No precache state is written to `mcla.toml`, `mcla_launcher.ini` or
  `mcla_ready.json`.
- The existing `mcla.exe` singleton check is the only interaction with Play: if
  the headless run is alive, a simultaneous Play request sees the engine process
  already running. No new Play lock or first-run dependency was added.

## Local proof

Commands run from the workspace root:

```powershell
cmd /c build.bat
$p = Start-Process .\out\mcla_launcher.exe -ArgumentList '--selftest' -Wait -PassThru
"selftest exit=$($p.ExitCode)"
node out/visual/precache-ui.cjs
node out/visual/precache-native.cjs
```

Results:

- `build.bat`: built `out/mcla_launcher.exe`.
- `--selftest`: exit `0`, including new checks (return codes 80–94):
  - ASCII, UTF-16LE and 1 MiB chunk-boundary detection of both contract tokens;
  - a flag-only binary is rejected, so the versioned marker is required;
  - legacy/absent engine rejected without invoking the runner;
  - exit `0` → `done`, exit `4` → `incomplete`, other code → `failed`,
    timeout → `timeout`, spawn failure → `failed`;
  - exact `--precache-pipelines` argument passed to the runner;
  - status JSON contains `state:'incomplete'` and `exitCode:4`;
  - a real hidden `CreateProcessW` run of a copied `where.exe` fixture with the
    contract literals appended, checking spawn, wait and exit-code capture. No
    game engine was started.
- `out/visual/precache-ui.cjs`: pass under headless Edge over loopback CDP with
  a stubbed `chrome.webview`, 650×446 viewport, no network and no engine. It
  checked row dispatch, every status label and toast, and that Play stays
  unlocked and still dispatches `launchGame`. Screenshot:
  `out/visual/precache-row.png`.
- `out/visual/precache-native.cjs`: pass end to end through the real launcher and
  real WebView2 host with a synthetic engine fixture, no game and no external
  network. The fixture advertises the flag and returns `4`, then `0`; the UI row
  reported `INCOMPLETE - EXIT 4` and `DONE - EXIT 0`, and the fixture's observed
  file recorded `flag 4` then `flag 0`, proving the argument and game-directory
  working directory. A second fixture without the contract reported
  `FLAG NOT SUPPORTED` and its launch marker was never written, proving the
  legacy engine was not started at all. Screenshot:
  `out/visual/precache-native.png`.
- Read-only audit of the locally installed engine at
  `C:\Users\abdullah\OneDrive\Documents\mcla pc\build\mcla.exe` (94,686,208
  bytes): both contract literals are present as ASCII. Its string table also
  contains `--precache-pipelines must be the only argument`,
  `PSO-PRECACHE result=`, `MCLA-PSO-PRECACHE-CLI-v1` and the `ready` /
  `incomplete` results. The engine was not executed.

## Limits

The real engine was never launched in this pass, so the reported exit codes and
driver-replay timing are the engine contract, not an observed run. The binary
scan proves that the contract is advertised; it does not prove the flag's runtime
behaviour. The 10-minute bound is a launcher policy and can be revisited if a
real replay needs longer.
