# An ARGV element's `to_i` reads past the end as nil, then 0 (1 REFUSED→PASS)

Date: 2026-11-04 (iteration 668)
Item: `STATE.md` frontier (1) — the owed `test_slice_length_overflow` row, taken
as the measured two-step fix (nil-tolerant `ARGV[i]` + a Nil overload) so the
exposure becomes a PASS instead of an owed DIFF.

## First measurement

Iteration 667 left `test_slice_length_overflow` at REFUSED→DIFF: the program
starts with `n = ARGV[0].to_i`, the corpus runs with no arguments, and the
emitted `sp_to_i_arg(ARGV[0_i64], 10_i64)` raised Crystal's IndexError where
Ruby answers nil and `nil.to_i` is 0.

## Change

* `cr_emit_call_special`'s `String#to_i` arm: when the receiver is an `ARGV[i]`
  index read, the read is emitted nil-tolerantly (`g->nil_ok = 1` around
  `cr_emit_recv`, so the index call spells `ARGV[i]?`).
* The `sp_to_i_arg` helper gains `def sp_to_i_arg(s : Nil, base) : Int64; 0_i64`.
  (The overload lives in the shared `sp_to_i_arg` block, so every program that
  uses the helper re-emits with one extra method — measured as a 52-program
  manifest delta, all of them run.)

## Validation

* `test_slice_length_overflow` now agrees with **live CRuby** line for line
  (`[]`/`""` answers for the no-argument run). Note the pinned `.expected` file
  assumes `n == INT64_MAX` — an ARGV-dependent oracle drift; the corpus judge is
  the live Ruby run, which is what was compared.
* Manifest delta 52 programs (the helper block only); all 52 were emitted and
  run: 44 PASS, 8 BUILDFAIL (their baseline statuses) and exactly one
  transition — `test_slice_length_overflow: REFUSED → PASS`. **0 regressions.**
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,579 expected / DIFF 32 (0 fixable, 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,268**. The iteration-667 exposure is
gone and no inventory row is needed.
