# Multiple career slots · proposed launcher and engine contract

## Current behavior

The engine opens one Documents save root per Windows account, with an install-local
fallback. XContent creation derives its package path from this root, the content type,
and the guest package name. Its user-index argument does not select a root. Enumeration
walks the same type directory. The current launcher imports the career into
`00000001/mc4.sav/mc4.sav` under that root. The profile-name preference affects the
in-game profile name and does not select a save directory.

Engine references are `src/kernel/xam.cpp:242`, `:258`, `:499`, `:512`,
`:660`, and `src/kernel/imports.cpp:674`. The existing
`MCLA_MENU_SAVE_PATH` affects settings persistence in
`src/hooks/wave3_menu.cpp:756`.

## Proposed engine boundary

- Add `MCLA_SAVE_ROOT` as a process-scoped absolute Windows directory. Resolve it
  once before guest code or save recovery runs. Validate an explicit directory
  before proceeding. An unavailable explicit root stops startup with the failed
  path so a career never falls back into another slot.
- An absent override selects the current Documents root and its existing
  install-local fallback. Keep `00000001/mc4.sav/mc4.sav`, content enumeration
  and the package format intact.
- Use the selected root for XContent create, open, enumeration and interrupted
  save recovery, including the corresponding `Backups` tree. An explicit slot
  performs recovery in its own directory only. Currently the recovery function
  also visits the install-local fallback independently of the effective root
  (`src/kernel/xam.cpp:377`).
- Supply a read-only `--save-root-contract` capability query that returns
  version `1` before the game initializes or accesses saves. Log the effective
  root at gameplay startup. The launcher can gate named careers when paired
  with an earlier executable.

## Proposed launcher boundary

- Preserve the existing career as the default entry. New entries are stored
  under `MCLA Saves/Profiles/<GUID>/`. Display names are launcher metadata.
  Selecting an entry changes the root for the next child process. It requires
  no rename, import, or copy of the current package.
- Support creating an empty career and importing a loose, validated Xenia save
  into a chosen career. For replacement, the existing import preview names
  the destination and backs up its prior content. The root is fixed for the
  lifetime of the game process.
- Probe engine support before enabling a named career. Older builds can still
  use the default entry and the existing Xenia import.

## Acceptance

In a disposable root, launch into two different careers from one installation.
Write and enumerate each independently. Simulate an interrupted save in one
career and confirm recovery is confined to its own root. Verify that opening,
creating or importing another career preserves the default career byte for byte.
Run the same checks against an invalid override and an older engine build.

The feature request follows the [LARecomp announcement](https://www.reddit.com/r/midnightclub/comments/1xggpcn/mcla_recompiled_larecomp_news/).
