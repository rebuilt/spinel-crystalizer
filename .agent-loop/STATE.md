# Loop state

Last updated: 2026-11-10 (iteration 880: fresh-array widening into the boxed carrier — 1 BUILDFAIL→PASS)
Base commit: `05981e039` (iteration 879; this commit adds 880)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 880 at `280255c20`.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,798 at HEAD** (iteration 880
landed after it); DIFF **32** (0 fixable, 26 structural / 6 environmental, **0
rows owed**); BUILDFAIL **175 at HEAD**; EXITDIFF 2; BUILDTIMEOUT 0; REFUSED
**7,152** (2,007 emitted). Corpus is **9,159** programs.
`test/crystal_corpus_baseline.txt` is re-baselined from that run (1,797 PASS).

Status (iteration 880, 2026-11-10): **a fresh array that a foreign element joins
becomes the boxed carrier (1 BUILDFAIL→PASS).**
`test/concat_value_unheld_receiver` covers `concat`/`push`/`unshift`/`insert` on
receivers no variable holds — literals, method values (`strs()`, `K.make()`,
`K.new.more()`) and values a builtin just built (`"a b".split`,
`[3,1].sort`, `(1..3).to_a`, `[1.5].map { }`). Ruby's arrays are heterogeneous,
so each answers an array holding both kinds; Crystal's `Array(T)#concat`/
`#insert` and `sp_store_any` are exactly typed (`Pointer(T)#copy_from` has no
widening form), and the existing `of T?` literal arm widened toward the
RECEIVER's kind and copied nothing. A gated helper family (`uses_widen_boxed`:
`sp_boxed_arr`, `sp_concat_boxed`, `sp_concat_boxed_n`, `sp_push_boxed`,
`sp_unshift_boxed`, `sp_insert_boxed`) copies such a value into the boxed
carrier. The emitter decides with element TOKENS
(`cr_arr_elem_token`/`cr_scalar_elem_token`; "MIXED" for a literal whose
elements disagree) and only for receivers `cr_recv_is_fresh_array` proves
nothing else holds (an array literal, a fresh builtin array call, or a
user/class method whose whole body is one array literal —
`cr_call_body_literal_array` resolves the class-constant receiver
`cr_call_literal_array` cannot). `insert` is limited to a non-negative literal
index (Ruby's `insert(-1, x)` appends, Crystal's does not); a block-bearing
receiver is parenthesised or its `do` binds to the helper; `String#bytes`
boxes through Int64 (UInt8 has no exact `sp_box` overload — the first version
BROKE the baselined PASS `test_push_onto_fresh_typed_array`, caught by the
targeted subset); and a `.class` inside such a block goes through
`sp_class_of_boxed` (`cr_in_block_of_widen_boxed`, which walks to the enclosing
block and asks the iterator's receiver). The target is byte-identical to CRuby
(28 lines); manifest delta exactly 3 programs (the target BUILDFAIL→**PASS** and
two baselined PASSes, both re-run and held). Gate green (`JOBS=12`; manifest
PASS, inventory PASS at 32 rows, ledger agree=109 refuse=18 diverge=2). Counts
at HEAD: **PASS 1,798 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 175 / REFUSED 7,152**.
Recorded in `experiments/2026-11-10-fresh-array-foreign-widening.md`. Next
frontier, evidence-ordered: (1) the mutable-String shared handle model (which
would retire iteration 877's two refusal shapes and the `each_line` sibling);
(2) the nilable-parameter model for `issue_3211`; (3) Struct's remaining
Enumerable surface (`each_with_index`, a blockless `each`); (4) the
nil-extension element model itself (`test_nil_narrowing_flag_window`, the
`copy_from` cluster); (5) the `Hash#[]=` key/value-kind clusters from the
BUILDFAIL survey.

## NEXT

The mutable-String shared handle model: one handle per String value, so the
`String`/`SpStr` split stops being observable (mixed-container element reads,
the `each_line` shape, iteration 877's two refusals). Why now: it is the measured
prerequisite of the `Hash#[]=` and `copy_from` clusters, so the other frontier
items sit downstream of it.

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
