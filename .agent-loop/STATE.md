# Loop state

Last updated: 2026-11-10 (iteration 886: baseline restore — `Math.lgamma` negative-pole sign; the driver's 2 regressions restored)
Base commit: `82f5807c2` (iteration 885; this commit adds 886)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 886.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,804 at HEAD** (iterations 880,
881, 882, 883, 884 and 885 landed after it; iteration 886 restored the two
regressions the driver's run `20261110-191314` reported); DIFF **32** (0
fixable, 26 structural / 6 environmental, **0 rows owed**); BUILDFAIL **172 at
HEAD**; EXITDIFF 2; BUILDTIMEOUT 0; REFUSED **7,149** (2,009 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from run
`20261110-091117` (1,797 PASS) and is UNCHANGED since (no full run has been
adopted).

Status (iteration 886, 2026-11-10): **baseline restore only, no new feature
work.** The driver's full run `20261110-191314` reported
`crystal_corpus_gate.sh` FAIL with two regressions (`test_issue_3016`,
`test_issue_3116`, both PASS→DIFF). The emitted programs were unchanged, so the
divergence was ORACLE drift: the reference `ruby` here is 4.0.9, which answers
`Math.lgamma` sign `-1` at EVERY negative integer pole (including `-0.0`) and
`+1` at `+0.0`, while the prelude helper still carried iteration 826's opposite
measurement (`+1` at the poles, `-1` only at `-0.0`). The interval rule beside it
(`floor(x)` odd → -1) already reproduces every non-integer row of the probed
surface, so only the pole arm changed: `sp_lgamma_sign` now answers
`return -1 if f == x`. A `uses_lgamma` gate on the helper was built and
REVERTED — it sits in the unconditional prelude, so dropping it from the 2,007
non-`lgamma` programs changes their text anyway and the manifest delta is the
whole corpus (2,009 programs) either way; the delta was reviewed instead (a
non-`lgamma` program differs by exactly that one line) and the six corpus
programs mentioning `lgamma` all match the baseline, with both regressions
restored. Note that `test/issue_3016.rb.expected` and
`test/issue_3116.rb.expected` record the OLD convention and are therefore stale
against Ruby 4.0.9; they are not edited (CRuby is the corpus oracle). Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=109 refuse=18
diverge=2). Counts at HEAD: **PASS 1,804 / DIFF 32 / EXITDIFF 2 / BUILDFAIL
172 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-lgamma-sign-baseline-restore.md`. The next FULL run must
re-baseline `test/crystal_emission_manifest.txt`'s whole-corpus delta and
re-run the corpus (an unconditional prelude edit cannot be validated by a
subset). Next frontier, evidence-ordered: (1) the BUILDFAIL survey's largest
clusters from run `20261110-091117` (the `sp_hash_store_any` fall-through family
is now parked under the boxed-container model, so take the next cluster);
(2) the nil-extension element model (`test_nil_narrowing_flag_window`); (3) the
Time-in-container readers (`test_time_in_container_accessors`, behind the parked
`Time#to_r` Rational debt); (4) the boxed `pop`/`shift` `T?` overload, which
needs a full loop-owned run.

Status (iteration 885, 2026-11-10): a maybe-nil CALL argument at a definite
parameter asserts (`cr_arg_needs_nn`; 2 BUILDFAIL→PASS). The full paragraph is
in `docs/internals/crystal-backend.md` (iteration 885) and
`experiments/2026-11-10-issue-3211-maybe-nil-arg.md`; the hash-local item it
measured is parked in `BLOCKERS.md` (2026-11-10).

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
