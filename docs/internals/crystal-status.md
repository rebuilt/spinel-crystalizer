# `crystal_status.sh` — the Crystal backend ledger command

Status: Tier A implemented (`scripts/crystal_status.sh`). Tier B (`--verify`) is
designed here and not yet built.

## Problem

No command prints the Crystal backend's verdict table. The numbers live in two
places that are never reconciled:

- `test/crystal_corpus_baseline.txt` — *measured* verdicts from the newest
  adopted corpus run, and what `crystal_corpus_gate.sh` enforces.
- `.agent-loop/STATE.md` — a hand-written "expected at HEAD" count that adds up
  the single-program gains landed after that run. It is a **claim**; nothing
  recomputes or checks it.

Between them sits `.agent-loop/corpus/history.tsv`, one row per corpus run: the
trend, already machine-readable.

The closest existing reports are `crystal_corpus_gate.sh` (one line:
`PASS (1591 PASS baselined, 0 regressions)`), `crystal_diff_inventory.sh` (DIFF
dispositions only), and the driver's internal `count_status`, which only speaks
during a loop run.

## Design

Two tiers, because "how many pass" has two honest answers.

### Tier A — default, instant, read-only (implemented)

Aggregate from files on disk; print the table with **provenance on every row**,
and print STATE.md's claim as a labelled claim that is never summed into the
measured count.

| Field | Source |
|---|---|
| verdict counts, total | `test/crystal_corpus_baseline.txt` |
| measured-run identity | newest `.agent-loop/corpus/<ts>/` carrying `meta.tsv`, `env.txt`, `results.txt`, `COMPLETE` |
| drift since that run | emitter/runtime commits: `git log --since=<run timestamp> -- src lib` |
| claim at HEAD | `STATE.md` header (`**N expected at HEAD**`) |
| trend | last rows of `.agent-loop/corpus/history.tsv` |
| DIFF dispositions | `test/crystal_diff_inventory.tsv` |

Rules:

- Never print a PASS number as measured unless it came from a results file.
- Count only `src/` and `lib/` commits as drift: docs, the handoff and the
  adoption commit cannot move a verdict, and counting them would make a stale
  claim look explained. The commit subjects are printed unparsed so a reader can
  add up the deltas the loop itself recorded; the tool never sums them itself.
- Never write to the repo, and never write under `.agent-loop/` (the loop is the
  sole writer there). Scratch goes to `/tmp/opencode` in Tier B.
- Exit 0 for any ledger; non-zero only for harness/usage error, the same rule
  `crystal_corpus_delta.sh` follows ("status counts never determine the exit
  code"). `--check` is the deliberate exception: it reports malformed or stale
  bookkeeping.

### Tier B — `--verify`, ~3-5 min (not built)

Re-measure HEAD instead of trusting prose. No new engine: pick the newest
complete run and call

    scripts/crystal_corpus_delta.sh --prev <run> /tmp/opencode/crystal-status-<ts> <jobs>

then `crystal_corpus_gate.sh` on the result, then print the same table with
`measured @ HEAD`. `--jobs` defaults to `nproc/3` because the loop is usually
building. Warn up front if `env.txt`'s toolchain differs, since that turns a
delta into a full rebuild.

Measured cost today (load average 21, loop running): the full 9,159-program
emission pass takes 71 s at `JOBS=8`; drift since the last measured run is
**54 programs**, all of which still emit, so ~54 builds ≈ 2-4 min.

## Traps

- **Do not** stamp `commit=` into `env.txt`: it is part of the cache fingerprint
  and would invalidate every cached verdict (a ~1,350-program full rebuild).
  Provenance is read from `git` at report time instead.
- The newest run directory may be an in-flight driver run; require `COMPLETE`.
- `results.txt` and the baseline are **space-padded**, not tab-separated;
  `history.tsv` is tab-separated. Two parsers, not one.
- The committed emission manifest tracks HEAD by construction; drift is HEAD vs
  the *run's* `emit.tsv`, never HEAD vs the manifest.
- The loop commits with `git add -A`, so a new untracked script can be swept into
  a loop commit. Commit it promptly.
- Rejected alternatives: deriving the at-HEAD delta from commit subjects
  (`+1 PASS` parses until someone rewords a message, then it is silently wrong);
  extending `crystal_agent_gate.sh` (it runs every turn); a metrics sidecar
  written by the loop (still a claim).

## Files

- `scripts/crystal_status.sh` — new; Tier A, `--json`, `--check`
- `AGENTS.md` — the command in the Crystal command block
- this document
- Not touched: `src/codegen_crystal.c`, `src/crystal_runtime.h`,
  `test/crystal_corpus_baseline.txt` (re-baselining stays a full-run decision),
  anything under `.agent-loop/`

## Verification

`bash -n`; run against the known state (PASS 1,592 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 273 / REFUSED 7,260 of 9,159); `--check` on the committed bookkeeping;
`--json` through a JSON parser; confirm every number against an independent
`awk` count.
