# Loop state

Last updated: 2026-11-10 (iteration 885: a maybe-nil CALL argument at a definite parameter asserts — 2 BUILDFAIL→PASS)
Base commit: `68e325a10` (iteration 884; this commit adds 885)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 885.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,804 at HEAD** (iterations 880,
881, 882, 883, 884 and 885 landed after it); DIFF **32** (0 fixable, 26
structural / 6 environmental, **0 rows owed**); BUILDFAIL **172 at HEAD**;
EXITDIFF 2; BUILDTIMEOUT 0; REFUSED **7,149** (2,009 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from that
run (1,797 PASS).

Status (iteration 885, 2026-11-10): **a maybe-nil CALL argument at a definite
parameter asserts (2 BUILDFAIL→PASS).** `def crash(value) = value.end_with?("o")`
is emitted with a definite `value : String` while the call site hands it
`maybe_string(true)` (a user method whose tail is `flag ? "foo" : nil`), which
Crystal rejects and Ruby passes through to the callee's own use.
`cr_scan_nilable_params` already widened a parameter for a literal nil and for a
seedless symbol fold; it now also recognises a call that MAY answer nil
(`cr_call_may_nil`), widening only when the callee's body TESTS the parameter
for nil (the guard narrows it). A body that uses it unconditionally keeps its
definite type and `cr_emit_arg1` asserts the argument through
`cr_arg_needs_nn` (resolved callee, concretely spelled parameter, no
`nilable`/`nullable_int` marker, no nil test in the body); `Object#not_nil!`
exists for every Crystal type, so a site whose inferred type is non-nilable is a
no-op. Manifest delta 11 programs, all re-run: two BUILDFAIL→PASS
(`test_issue_3211`, `test_nil_typed_arg_object_param`), eight baselined PASSes
hold, and the pre-existing DIFF `test_paren_def_body_versions` prints the same
six lines before and after. The frontier's hash-local item
(`test_string_hash_alias_block_param_store`) was measured and PARKED: the boxed
carrier alone does not build, carrier plus an unboxing `<<` arm answers
`{dirs: "a"}` where CRuby answers `{dirs: "ax"}`, and only the third piece (a
yielded String as a mutable `SpStr` handle) reaches CRuby's answer. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=109 refuse=18
diverge=2). Counts at HEAD: **PASS 1,804 / DIFF 32 / EXITDIFF 2 / BUILDFAIL
172 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-issue-3211-maybe-nil-arg.md` and
`experiments/2026-11-10-hash-alias-param-store.md`. Next frontier,
evidence-ordered: (1) the BUILDFAIL survey's largest clusters from run
`20261110-091117` (the `sp_hash_store_any` fall-through family is now parked
under the boxed-container model, so take the next cluster); (2) the
nil-extension element model (`test_nil_narrowing_flag_window`); (3) the
Time-in-container readers (`test_time_in_container_accessors`, behind the parked
`Time#to_r` Rational debt); (4) the boxed `pop`/`shift` `T?` overload, which
needs a full loop-owned run.

## NEXT

Re-survey the BUILDFAIL clusters from run `20261110-091117` and take the
largest one that is not already parked:

```sh
bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261110-091117
```

The known-parked families to skip: the `sp_hash_store_any` fall-through (needs
the boxed-container model, see BLOCKERS 2026-11-10) and the two analyzer-side
rungs (`class_eval` nested text, multi-assign index lowering). The cheapest
first candidate already sized is the nil-extension element model for
`test_nil_narrowing_flag_window` (`b[5] = 9` on an array literal grows and pads
with nils, a DIFF measured at iteration 584); measure whether the existing
`cr_gap_read_ok`/`cr_arr_gap_store` ivar-and-local gap model can take a LOCAL
bound to a literal in that program, and if the store needs a widened ELEMENT
type (`Array(T?)`), park it next to `test_or_default_never_nil`'s live-write
model. One program's mechanism per turn.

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
