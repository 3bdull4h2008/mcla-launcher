# MCLA launcher — fidelity plan to the in-game pause menu

The current launcher uses the in-game PAUSE and MODES frames as its visual reference.
The frame follows their perspective, rounded silver outline, dark panel, separated
footer, three-tab strip and white icons in dashed rings. The home has two launcher
actions. Q/E, the shoulder buttons and the visible tab icons cycle through the
launcher screens. Keyboard, Xbox and PlayStation prompts reflect the active input.

For local verification, compare the four panels in `out/visual/retail-fidelity.png`.
The launcher captures are `out/visual/retail-home.png`, `out/visual/retail-display.png`
and `out/visual/retail-ar.png`. The in-game source frames are opaque RGB composites.
Their alpha and the pixels behind the panel would require separate source layers or
matched background frames.

## Current fidelity pass · 2026-12-02

The implemented launcher matches the PAUSE reference in these scoped areas:

- **Latin rows** use bundled OFL Electrolize
  (`ui/fonts/electrolize-regular.woff2`). An installed `Dev Gothic` is preferred through
  `local()`, scaled with `size-adjust: 113%`. The downloaded Dev Gothic specimen has
  `fsType 2` (embedding not permitted) and is **not** bundled.
- **Latin titles** use bundled OFL Aldrich (`ui/fonts/aldrich-regular.woff2`).
- **Arabic** keeps Noto Sans Arabic Bold with its own metrics and RTL stack.
- **Selection marker** is a 17 x 14 px cyan gradient triangle, mirrored in RTL, with a
  20 px selected-text offset.
- **Opener** is a 430 ms linear translation/fade with sampled 15%, 36% and 62%
  keyframes. Tab exit is 183 ms and tab entry is 250 ms.
- **Selected tab** uses a static dashed ring plus a 450 ms traveling glow, reversed in RTL.

Evidence is in `out/visual/pause-font-arrow-motion.png`, with the measured opener
positions/opacities in `out/visual/pause-opener-metrics.json`, the browser assertions
in `out/visual/geometry-motion.cjs`, and the equal-bar-width selection comparison in
`out/visual/pause-selection-normalized.png`. Captures use a stubbed WebView bridge and
synthetic fixtures. Font matching is approximate: the exact in-game font file is not
identified or hash-verified, and no pixel-identical glyph claim is made.

## Historical design study

## 1. Reference material already extracted

Source video: `Midnight Club Los Angeles 60fps - RPCS3 Configuration settings Benchmark.mp4`.

| Timestamp | Frame | Use |
|---|---|---|
| 1.6 s | `PAUSE` | simple two-row menu, header icons, footer |
| 2.2 s | `MODES` | full six-row menu, L1/R1 boxes, icon set |

Working crops are in `%TEMP%\opencode\rpc_full\` and `%TEMP%\opencode\rpc_sharp\`.
`docs/reference_pause_menu.png` is the committed crop from the earlier pass.
`docs/reference_pause_sharp.png` and `docs/reference_modes_sharp.png` are the sharpened
full-resolution references used by the current comparison.

## 2. Findings from frame-by-frame analysis

### 2.1 English font

The in-game face was earlier approximated as **Ooh Bahn Fixed Width** by Benjamin Posch.
That identification is not hash-verified, and the launcher no longer bundles Ooh Bahn.

- Current stack: optional installed `Dev Gothic`, then bundled OFL Electrolize for Latin rows,
  and bundled OFL Aldrich for Latin titles.
- The Dev Gothic specimen downloaded for comparison has `fsType 2`; only a locally installed
  copy can be used, so most machines will see Electrolize.
- Arabic remains Noto Sans Arabic Bold. Font notices are in `ui/fonts/`.

The comparison in `out/visual/pause-font-arrow-motion.png` records the visible result. It does
not establish that the original font, its weight or its metrics have been recovered exactly.

### 2.2 Panel frame

The in-game panel is two visual layers:

1. **Outer frame** — crisp silver/gray outline, rounded but nearly straight corners, inner shadow.
2. **Inner panel** — dark translucent fill with a subtle blur of the 3D scene behind it.

The launcher now renders an outer silver bezel (`.bezel-outer`) around a translucent inner
bezel (`.bezel-inner`) and the dark `.hud-screen`; the panel blur is exposed as a launcher
preference. The reference itself is still an opaque video composite, so only the visible
layering can be compared.

### 2.3 Selected tab ring

The frame-diff analysis (21 consecutive 60 fps frames around the active tab) shows:

- the **dashed ring is static**;
- a **bright arc/comet travels around it**;
- the arc changes position while the dash pattern stays fixed.

Current implementation keeps the dashes static and rotates a masked highlight (`disc-glow`)
at 450 ms per revolution, reversed under `html[dir="rtl"]`. `out/visual/geometry-motion.cjs`
checks the stationary ring, the moving glow, RTL reversal and reduced-motion behaviour.

### 2.4 Header buttons and icons

The game header contains, left→right:

- `L1` grey shoulder box;
- pause icon inside a dashed ring;
- gamepad icon inside a dashed ring + yellow tab title;
- checkmark icon inside a dashed ring;
- `R1` grey shoulder box.

The launcher implements that order with pause, gamepad and check icons in dashed rings. On
keyboard it shows `Q`/`E`; with a detected Xbox or PlayStation pad it shows `LB`/`RB` or
`L1`/`R1`. The same-copy evidence image shows the PC variant; the console variant is covered
by the browser smoke test.

### 2.5 Rows and navigation

- Row text is white; selected row text is cyan on a teal gradient with a small triangle.
- Row alignment stays per-language (right for RTL, left for LTR) per owner decision.
- Navigation: tabs only with Q/E or shoulder buttons; arrows change the highlighted row's value.
- Footer: `EXIT / ESC` and `ACCEPT / ENTER` mirrored in RTL.

## 3. Implementation phases

Phases A–F are implemented in the working tree. Phase G's commit, push, release upload and
hash verification are intentionally outside this review pass.

### Phase A — reference assets

1. Extract clean 1280×720 frames at 1.6 s and 2.2 s with ffmpeg.
2. Apply `lanczos` upscale + `unsharp`, save to `docs/reference_pause_*.png`.
3. Add a small comparison note listing measured colors (yellow `#e8de2a`, cyan `#44f6f6`,
   panel fill, border gray).

Acceptance: both reference images are committed and viewable.

### Phase B — Latin typography

1. Bundle OFL Electrolize for Latin rows and OFL Aldrich for Latin titles; register both in
   `tools/gen_rc.py` and `ensureBundledResources()` so they travel inside the single executable.
2. Prefer an installed `Dev Gothic` via `local()` with `size-adjust: 113%`. The downloaded
   specimen has `fsType 2` and must not be embedded.
3. Keep Noto Sans Arabic Bold first in the RTL stack so Arabic metrics are unaffected.
4. Record the visible comparison without claiming an exact font file or hash.

Acceptance: both bundled faces load from the executable, Arabic does not regress, and
`out/visual/pause-font-arrow-motion.png` shows the same words beside the retail frame.

### Phase C — two-layer panel

1. In `ui/index.html`, wrap the existing `.hud-screen` in an outer frame element or add
   `::before`/`::after` layers.
2. Outer layer: crisp `1–2px` border, rgba gray, small radius, inset shadow.
3. Inner layer: existing dark translucent fill + `backdrop-filter: blur(...)` matching the game.
4. Ensure both layers participate in RTL and the 3D tilt animation.

Acceptance: screenshot comparison shows a distinct outer frame and blurred inner panel.

### Phase D — header icons and buttons

1. Extend `makeDashedIconSvg()` with `pause`, `gamepad`, `check` symbols.
2. Extend `makePromptIcon()` to render the game-style `L1`/`R1` shoulder boxes (currently Q/E
   for PC input; keep Q/E as the keyboard equivalent in the title attribute).
3. Set the active tab icon to the gamepad symbol used in the reference.
4. Keep all icons inside dashed rings; keep the yellow title.

Acceptance: header matches the reference icon order and styling in both LTR and RTL.

### Phase E — moving glow, static ring

1. Keep the dashed circle static.
2. Rotate a masked highlight arc over the same ring at the sampled 450 ms period.
3. Under `html[dir="rtl"]`, reverse the highlight direction.
4. Do not rotate the inner icon.

Acceptance: a 60 fps capture shows a stationary dash pattern and a moving highlight arc,
mirrored in Arabic. This pass asserts the DOM/animation state; it does not record a new
60 fps video.

### Phase F — rows, footer, full RTL sweep

1. Keep row alignment per language (already decided).
2. Re-check separators, font sizes, cyan selected text, triangle, footer prompts.
3. Apply frame/glow changes to every tab, not just the first.
4. Re-run the full interaction matrix: every row, cycle, text input, key binding, action button,
   locked state, six languages, new font, both directions.

### Phase G — delivery

1. Compile the extracted inline scripts and compare the embedded `MCLA_DEFAULT_SCHEMA` with
   `ui/launcher.schema.json`.
2. Run `build.bat`, a fresh `--selftest`, `out/visual/geometry-motion.cjs`,
   `out/visual/smoke.cjs`, the isolated `out/visual/native.ps1`, and the scratch ISO preflight.
3. Commit, push, upload and hash verification are outside this review pass.

## 4. Open questions for the owner

- **Q1 — Ooh Bahn licence (resolved):** do not bundle it. Use OFL Electrolize and Aldrich and
  an optional local Dev Gothic.
- **Q2 — Glow colour/speed (resolved):** 450 ms sampled from the reference; the launcher exposes
  a speed preference.
- **Q3 — Shoulder labels (resolved):** show `Q`/`E` on keyboard and `LB`/`RB` or `L1`/`R1` when a
  standard-mapped pad is active, inside the game-style box.
- **Q4 — Reference set (resolved for this pass):** the fresh controlled comparison replaces the
  stale opener row in `out/visual/pause-font-arrow-motion.png`; the sharpened retail crops remain
  the reference.

## 5. Risks

- The Dev Gothic specimen has `fsType 2`; embedding it would violate the font's permissions. It
  stays a `local()` preference only.
- The original font file is not hash-verified. Electrolize/Aldrich are close visible substitutes,
  not a proven glyph-for-glyph match.
- Heavy backdrop blur costs GPU time in WebView2; keep blur radius small and measure.
- Arabic `Noto Sans Arabic` and the Latin stack must not affect each other; keep the Arabic face
  first under RTL and test both directions.
