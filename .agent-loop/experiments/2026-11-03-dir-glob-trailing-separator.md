# 2026-11-03 (24) — `Dir.glob` with a trailing separator follows symlinked dirs and walks `**/` (1 DIFF→PASS)

## The row

`test_dir_glob_slash_and_dedup` (issue #4258) needed three CRuby glob facts, and
the emitter's `sp_glob` helper (gated by `uses_glob`, so only programs that call
`Dir.glob` change) missed two of them:

| pattern | CRuby | Crystal `Dir.glob` |
|---|---|---|
| `a/*/` | `["a/b/", "a/link/"]` (follows the symlink, keeps the `/`) | `["a/b/"]` |
| `**/` | `["a/", "a/b/", "a/b/c/"]` (recursive, does NOT descend a symlink) | raises `Unreachable` |
| `a/t.rs/` | `[]` (a file is not a directory) | `[]` |

## Change

`sp_glob` now handles a pattern ending in a separator itself:

- a non-`**` pattern: glob the base and keep the entries `File.directory?`
  accepts (which follows a symlink), appending the separator back;
- a `**/` pattern: a recursive walk from the prefix that uses
  `File.info(path, follow_symlinks: false)` so a symlinked directory is
  listed-but-not-descended, collecting each directory once with the separator.

A `**` pattern that does NOT end in a separator keeps Crystal's own walk (the
recursive file patterns already matched).

## Result

`test_dir_glob_slash_and_dedup` is byte-identical to CRuby. The manifest delta is
7 programs (those that call `Dir.glob`); all were re-run through the corpus
harness: 6 PASS stay PASS and the target goes **DIFF→PASS** — 0 regressions.

Counts at HEAD: PASS **1,522** expected, DIFF 52, BUILDFAIL 307. Owed at the next
adoption: REMOVE the `test_dir_glob_slash_and_dedup` row.
