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
  bookkeeping, and it exits 3.

`--check` is split into two kinds of assertion, because the first kind cannot
catch the failure the project actually hit (a baseline 159 PASSes behind a
self-consistent, five-day-old ledger that passed every shape check):

- **shape** — the baseline has one row per corpus program, every adopted verdict
  names a real program, the DIFF inventory has one row per DIFF, and
  `crystal_diff_inventory.sh` accepts the ledger;
- **freshness** — the newest `COMPLETE` run is no older than
  `CRYSTAL_STATUS_MAX_AGE_H` (24) and no more than `CRYSTAL_STATUS_MAX_COMMITS`
  (10) emitter commits behind HEAD (counted by ancestry from the run's
  `provenance.tsv` `head=`, not by wall-clock); the newest run's OWN DIFFs are
  all classified (checking the baseline instead is what let six runs record
  `inventory rc 1` unnoticed); the newest `kind=full` run is no older than
  `CRYSTAL_STATUS_FULL_MAX_AGE_H` (168); and STATE.md's `claim:` line parses.

It also prints one **informational** line — never an assertion, so it cannot
change the exit status — saying whether a driver is writing *this* checkout:

```
  info  crystalizer loop: RUNNING for this tree (pid 441331)
  info  crystalizer loop: stopped (no driver writing this tree)
```

Several unrelated loops can run on one host, so a process counts only when the
directory it `chdir`'d to is this repo (the driver cds to the root itself) and
`agent_loop.sh` is its own argv element; a `bash -c '… agent_loop.sh …'`
launcher whose command string merely contains the name does not count, and
another project's loop is excluded by the cwd test. When `.agent-loop/STOP`
exists the line appends what that means for the state it just reported: a
running driver finishes the step in flight and exits, and a stopped loop notes
that a newly started driver would exit instead of working.

The claim line is the other half of the same fix. The tool used to read the
"expected at HEAD" sentence with a regex, and that regex stopped matching when
the header's prose style changed — so the "claim exceeds the measured run" warning
silently stopped printing for weeks. The machine-readable line has no prose to
drift:

```
claim: pass=2151 diff=34 exitdiff=2 buildfail=107 refused=6865 measured=20261120-054418
```

`--check` FAILS when that line is missing or unparseable, which is the property
the prose parser lacked.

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
  Provenance goes in `provenance.tsv` beside `COMPLETE` (`kind=`, `head=`,
  `dirty=`, `finished=`) and never into the fingerprint; `--check` reads it, and
  a run from before that file exists falls back to the directory timestamp.
- A run whose `provenance.tsv` says `dirty=` non-zero was measured on an
  uncommitted tree; the ledger prints that, because such a run cannot anchor a
  "commits since" count exactly.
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
