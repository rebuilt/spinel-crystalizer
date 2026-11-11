# Loop state

Last updated: 2026-11-10 (iteration 887: nil-gap model on an ALIASED local — 1 DIFF→PASS)
Base commit: `f0bc3f527` (iteration 886; this commit adds 887)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 887.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,805 at HEAD** (iterations 880,
881, 882, 883, 884 and 885 landed after it; iteration 886 restored the two
regressions the driver's run `20261110-191314` reported; iteration 887 lands the
aliased-local gap model); DIFF **31** (0 fixable, **1 row owed** for removal —
`test_nil_narrowing_flag_window`, now PASS); BUILDFAIL **172 at HEAD**; EXITDIFF 2; BUILDTIMEOUT 0; REFUSED **7,149** (2,009 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from run
`20261110-091117` (1,797 PASS) and is UNCHANGED since (no full run has been
adopted).

Status (iteration 885, 2026-11-10): a maybe-nil CALL argument at a definite
parameter asserts (`cr_arg_needs_nn`; 2 BUILDFAIL→PASS). The full paragraph is
in `docs/internals/crystal-backend.md` (iteration 885) and
`experiments/2026-11-10-issue-3211-maybe-nil-arg.md`; the hash-local item it
measured is parked in `BLOCKERS.md` (2026-11-10).

Status (iteration 887, 2026-11-10): **the nil-gap model on an ALIASED local (1
DIFF→PASS).** `b = a.each_slice(2) { }` answers `a` ITSELF in Ruby and the
emitter already spelled that value `a.tap { … }`, but then wrapped it in
`sp_nilable(a)` — a COPY (`a.map { … }`) — so the gap store `b[5] = 9` grew the
copy while `a` kept three elements (`test_nil_narrowing_flag_window` printed
three booleans where CRuby prints six). A hand-patch proved the model first (the
widened ROOT `([1,2,3] of Int64?)`, the identity spelling and the existing
`sp_arr_gap_store` are byte-identical to CRuby). `cr_scan_gap_arrays` now follows
the alias: when a local's only write is a self-returning iterator call
(`cr_iter_returns_self`) with a block over a local whose own only write is an
array literal, the ROOT is pinned for the widened element type (its literal
decides `T?`) and the alias is pinned into `gap_arrays` (its store takes the gap
helper) and into the new `gap_aliases` set, which keeps its declaration the plain
identity instead of the copy; the hole is proven on the name the program writes
and the length comes from the root. `cr_gap_read_ok` gained the arms that make a
widened local's reads admissible: a self-returning block iterator's receiver is
the array itself, an array query (`size`/`length`/`empty?`) or nil predicate
(`is_a?`/`kind_of?`/`instance_of?`/`nil?`) on the value tolerates nil, and a
local element read recurses into the `[]` call's own consumption. One trap was
measured and corrected: the ivar element-read arm RETURNS its recursion, so
generalising it to locals intercepted `a[1] == nil` before the comparison arm and
turned the baselined PASS `test_user_eq_on_nil_slot` into a named refusal; the
local form therefore only ADDS an acceptance and falls through otherwise.
Manifest delta is exactly the target (2,009 emitted / 7,150 refused, totals
unchanged) and a 5-program gap-model subset (the target,
`test_user_eq_on_nil_slot`, `test_or_default_never_nil`,
`test_array_literal_range_past_end`, `test_massign_underfill_nil`) reports five
PASS. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,805 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 172 / REFUSED 7,149**; the target's inventory row is
removed at adoption. Recorded in `experiments/2026-11-10-gap-alias-local.md`.

Status (iteration 886, 2026-11-10), superseded: baseline restore of the two
oracle-drift regressions (`Math.lgamma`'s negative-pole sign, `sp_lgamma_sign`
now `return -1 if f == x`; Ruby 4.0.9 answers -1 at every negative integer pole
including -0.0). Full paragraph in `docs/internals/crystal-backend.md`
(iteration 886) and `experiments/2026-11-10-lgamma-sign-baseline-restore.md`.

## NEXT

Measure the Time READER family, the largest coherent non-parked frontier left by
the BUILDFAIL survey of run `20261110-191314` (every cluster >= 2 is now a parked
family: the `sp_hash_store_any` fall-through and `Pointer#copy_from` under the
boxed-container model, the `Array(…)#<<`/`[]` union families under the
emitted-member-list rung, the analyzer-side `class_eval`/multi-assign rungs).
Target programs, both singletons in the survey's tail:

```sh
grep -n "tv_sec\|subsec" .agent-loop/corpus/20261110-191314/logs/*.build | head
```

`test_time_in_container_accessors` (`undefined method 'tv_sec' for Time`) and
`test_time_at_subsec` (`undefined method 'subsec' for Time`). Cheapest
experiment: emit both, list every Time reader they use, and check which ones the
existing Time surface (`sp_time_*` helpers, the `TY_TIME` arms) already answers
versus which need `Time#to_r` (the parked Rational debt) — if a program needs
`to_r`, park it with that measurement and take the next singleton family
(`test_value_leaves_logic`'s block-parameter widening wall is already parked, so
prefer `test_dup_untyped_index_write_shape`'s union indexing, whose unblock is
the parked emitted-member list, only if nothing un-parked remains). One
program's mechanism per turn.
