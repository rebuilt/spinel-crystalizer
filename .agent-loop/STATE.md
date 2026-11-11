# Loop state

Last updated: 2026-11-10 (iteration 883: stored blockless pair enumerator — 1 BUILDFAIL→PASS)
Base commit: `a79987ab4` (iteration 882; this commit adds 883)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 883.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,801 at HEAD** (iterations 880,
881, 882 and 883 landed after it); DIFF **32** (0 fixable, 26 structural / 6
environmental, **0 rows owed**); BUILDFAIL **175 at HEAD**; EXITDIFF 2;
BUILDTIMEOUT 0; REFUSED **7,149** (2,009 emitted). Corpus is **9,159**
programs. `test/crystal_corpus_baseline.txt` is re-baselined from that run
(1,797 PASS).

Status (iteration 883, 2026-11-10): **a stored blockless pair enumerator is
Ruby's Enumerator (1 BUILDFAIL→PASS).** The blockless `each_with_index` arm
always materialized an `Array(Tuple(elem, Int32))`, which a chain needs but a
stored value cannot use: `e = arr.each_with_index; e.next` has no `next` on an
Array. A value use that is not another call's receiver (the same
`g->cur_ctx.value && !chain_recv` split `cr_emit_with_index_chain` uses) now
emits `Enumerator.new(... each_with_index.map { |e, i| [e, i.to_i64] }.to_a)` —
the runtime wrapper's next/peek/rewind and whole-pair size — while a chain keeps
the Array. The analyzer rewrites the Struct shape to the same call
(`pr.each_with_index` becomes `pr.to_a().each_with_index`), so both receivers
take the one arm. Manifest delta is exactly one program (no other emitted
program holds a value-position blockless `each_with_index`); the target
`test_struct_each_with_index_blockless` goes REFUSED→**PASS** byte-identical to
CRuby, and the 143-program
`*each_with_index*`/`*enumerator*`/`*with_index*`/`struct_each*` subset shows
that single transition. 0 PASS regressions. Gate green (`JOBS=12`; manifest
PASS, inventory PASS at 32 rows, ledger agree=109 refuse=18 diverge=2). Counts
at HEAD: **PASS 1,801 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 175 / REFUSED 7,149**.
Recorded in `experiments/2026-11-10-stored-pair-enumerator.md`. Next frontier,
evidence-ordered: (1) the mixed-kind container STORE clusters from the
BUILDFAIL survey (largest cluster 3, the `copy_from` nilable element); (2) the
rest of the handle model — the `String`/`SpStr` split is still observable in a
mixed container (`test_string_hash_alias_block_param_store`); (3) the
nilable-parameter model for `issue_3211`; (4) the nil-extension element model
itself (`test_nil_narrowing_flag_window`); (5) the Time-in-container readers
(`test_time_in_container_accessors`, behind the parked `Time#to_r` Rational
debt).

## NEXT

The mixed-kind container STORE clusters from the BUILDFAIL survey of run
`20261110-091117`: `test_hash_store_via_local_from_param_element` (`r =
block[:attrs].dup; r["y"] = "2"`), `test_array_aset_boxed_index_widens`, and
`test_string_hash_alias_block_param_store`. A store of a foreign KIND into a
typed container (`Hash(Symbol, …)#[]=` given a String key, `Array(Int64)#[]=`
given a String value) is the boxed-container model BLOCKERS.md records, but
these also fail with the store written DIRECTLY through the element read
(`block[:attrs]["y"] = "2"`), which is the cheaper first slice. Cheapest
experiment: emit that direct form (`bin/spinel --target crystal ... -S`),
`crystal build` it, and read the first error to learn whether the store reaches
the literal and which arm (`sp_hash_store_any`/`sp_store_any`) was chosen; then
decide between a pre-pass that widens the literal (as `cr_const_hash_widens`
does for constants) and the full boxed model. A named refusal is the fallback.
One program's mechanism per turn.

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- **The boxed `pop`/`shift` answer is blocked by the runtime layout.** Two
  BUILDFAILs fail on `sum += items.pop` because `sp_arr_pop`/`sp_arr_shift`
  always answer a boxed `SpValue`, so the local is an `SpValue` and Crystal's
  `Int64#+` rejects it. The right fix is a `T?` overload for a concrete array,
  but both helpers live in the UNCONDITIONAL runtime block
  (`src/crystal_runtime.h`), so editing them re-emits all 1,636 programs and
  cannot be validated by a subset — it needs a full loop-owned run (the same
  constraint recorded for `sp_arr_min`/`sp_arr_max` at iteration 304). Probed:
  the emitter does not register such a local as nilable (`cr_node_is_spvalue`
  is pin-based), so the `T?` overload also needs the nil-use tally to learn
  about `sp_arr_pop`/`sp_arr_shift` results.
- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

## History pointer

The per-iteration status paragraphs (iterations 167-879), the stale frontier
queues and the pre-loop bootstrap notes moved to `.agent-loop/state-archive.md`
on 2026-11-10, so the driver's handoff and a fresh turn read a small file. The
authoritative phase history is `docs/internals/crystal-backend.md` (one entry per
iteration) and the per-rung measurements are in `.agent-loop/experiments/`. This
file is only the current status, the `## NEXT` item, and the open questions.
