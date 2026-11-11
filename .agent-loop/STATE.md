# Loop state

Last updated: 2026-11-10 (iteration 889: `first(n)`/`last(n)` Hash and Nil arms — 1 BUILDFAIL→PASS)
Base commit: `34502fbb8` (iteration 888; this commit adds 889)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 889.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,808 at HEAD** (iterations 880,
881, 882, 883, 884, 885, 887, 888 and 889 landed after it; iteration 886 restored
the two regressions the driver's run `20261110-191314` reported; iteration 889
adds `first(n)`/`last(n)`'s Hash and Nil arms); DIFF **31** (0 fixable;
the inventory still carries the stale `test_nil_narrowing_flag_window` row,
removed at adoption); BUILDFAIL **169 at HEAD**; EXITDIFF 2; BUILDTIMEOUT 0;
REFUSED **7,149** (2,009 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from run
`20261110-091117` (1,797 PASS) and is UNCHANGED since (no full run has been
adopted).

Status (iteration 885, 2026-11-10): a maybe-nil CALL argument at a definite
parameter asserts (`cr_arg_needs_nn`; 2 BUILDFAIL→PASS). The full paragraph is
in `docs/internals/crystal-backend.md` (iteration 885) and
`experiments/2026-11-10-issue-3211-maybe-nil-arg.md`; the hash-local item it
measured is parked in `BLOCKERS.md` (2026-11-10).

Status (iteration 889, 2026-11-10): **`first(n)`/`last(n)` — the Hash and Nil arms
(1 BUILDFAIL→PASS).** `test_poly_first_last_n` passes a
`Hash(String, Int64) | Nil` value as an ARGUMENT to the gated `sp_arr_head`
helper, so the maybe-nil RECEIVER path never applies and Crystal instantiates the
untyped parameter with the union, where `first` has no `nil` member. The helper
text is now a `case a`: `sp_arr_head` answers a Hash's `[k, v]` pairs
(`Enumerable#first`) and raises Ruby's `undefined method 'first' for nil`;
`sp_arr_tail` raises Ruby's `… for nil` / `… for an instance of Hash` (a first
attempt gave the tail a Hash arm answering the pairs, which the CRuby probe
disproved — `Enumerable` has no `last`). The emit site also sets
`uses_no_method_error` so the class is defined. Manifest delta is exactly the 21
programs that emit the helper; all 21 re-run (18 PASS / 3 BUILDFAIL) with the
target the only transition. Counts at HEAD: **PASS 1,808 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 169 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-first-last-count-arms.md`.

Status (iteration 888, 2026-11-10), superseded: **Time's Rational-valued readers and Time
element reads (2 BUILDFAIL→PASS).** The BUILDFAIL survey's last un-parked
cluster. Two gaps: the Time field arms require a statically Time receiver, and
an element read of a container literal (`a001[0]`, `h003[:k]`) is `TY_UNKNOWN`,
so even `tv_sec` (long spelled `to_unix`) never fired there — the new
`cr_time_lit_all`/`cr_expr_is_time_elem` accept such a read, gated on EVERY
element of the literal being `TY_TIME`; and `to_r`/`subsec` answer a Rational,
which Crystal has no type for, so the `uses_time_rational`-gated prelude
appends a small `SpRational` (`inspect` `(n/d)`, `to_s` `n/d`) with
`sp_rat_make`/`sp_time_to_r`/`sp_time_subsec` (Integer 0 for a whole second, as
Ruby 4.0 answers). Both targets were hand-patched byte-identical to CRuby
first. Manifest delta is exactly 3 programs (the two targets and
`test_time_in_container`, whose `b[0].to_f` now takes the field arm; re-run,
still byte-identical). Gate green. Counts at HEAD: **PASS 1,807 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 170 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-time-rational-readers.md`.

Status (iteration 887, 2026-11-10), superseded: **the nil-gap model on an
ALIASED local (1 DIFF→PASS).** `b = a.each_slice(2) { }` answers `a` ITSELF in Ruby and the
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

Take the BLOCKLESS `index` family: `test_array_index_blockless_enum` fails at
`__enum_src_9.index()` (`wrong number of arguments for 'Array(…)#index'`),
i.e. Ruby's `a.index` with no argument and no block answers the receiver's
Enumerator (`a.each`), exactly the shape iteration 657 already gave
`select`/`reject`/`find_all`/`filter_map` (`cr_blockless_enum_sel`). Measure
first:

```sh
cat test/array_index_blockless_enum.rb
bin/spinel --target crystal test/array_index_blockless_enum.rb -S | grep -n "index"
```

The gates to check before widening anything: the call must be `argc == 0 &&
block < 0`, the receiver a definite Array/Range (or a stored enumerator), and no
program-defined `index` may be shadowed (`cr_user_method_ok`). `rindex` and
`Enumerable#find_index` (`cr_emit_...` in the 809/804 rungs) are the neighbours
whose blockless forms must keep their current spelling. Then run the
`*index*`/`*enum*` subset through `scripts/crystal_corpus.sh` and the full gate.

If that family turns out to need the stored-enumerator model (the parked
`.next`/`rewind` rung), park it with the measurement and take the next survey
singleton (`test_case_nilable_int_subject`'s `Comparable#>=` on a
`Int64 | Nil` receiver is the next bounded one: a gated nil arm raising Ruby's
`NoMethodError` for `nil >= x`).

