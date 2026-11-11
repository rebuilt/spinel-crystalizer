# Loop state

Last updated: 2026-11-10 (iteration 882: Struct's Enumerable surface — 1 BUILDFAIL→PASS)
Base commit: `b16d9c5ff` (iteration 881; this commit adds 882)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 882.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,800 at HEAD** (iterations 880,
881 and 882 landed after it); DIFF **32** (0 fixable, 26 structural / 6
environmental, **0 rows owed**); BUILDFAIL **176 at HEAD**; EXITDIFF 2;
BUILDTIMEOUT 0; REFUSED **7,150** (2,009 emitted). Corpus is **9,159**
programs. `test/crystal_corpus_baseline.txt` is re-baselined from that run
(1,797 PASS).

Status (iteration 882, 2026-11-10): **a Struct instance answers Enumerable
(1 BUILDFAIL→PASS).** The analyzer models `each`/`each_pair`/`each_with_index`
on a Struct (`synth_struct_each`) but `cr_emit_class` walks the class body's
AST, so the emitted class had none of them: `each_with_index` was a build error
and a UNION receiver (`[pt, [10, 20]]`, arms Point and Array) could not call
`each` at all. A pure Struct now emits `include Enumerable(<member union>)`,
`def each(&)`, a no-block `def each : Enumerator(<union>)` and
`def each_with_index : Enumerator(Tuple(<union>, Int32))`; Crystal overloads on
block presence, so the blockless forms answer the runtime materialized
Enumerator as Ruby does. A member named after any Enumerable method keeps the
struct's accessor precedence, and a Struct ancestor (which already inherits the
module and `each`) is skipped. The blockless-`each` path (`__enum_to_a`) is
answered as `(recv).to_a` and refused when the value only reaches
`next`/`peek`/`rewind`. Manifest delta is exactly the 50 emitted `Struct.new`
programs; all 451 Struct-using programs were re-run: target
`test_poly_each_struct_reaches` BUILDFAIL→**PASS** (byte-identical to CRuby),
`test_struct_each_with_index_blockless` REFUSED→BUILDFAIL exposure, 0 PASS
regressions. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,800 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 176 / REFUSED 7,150**. Recorded in
`experiments/2026-11-10-struct-enumerable.md`. Next frontier,
evidence-ordered: (1) the STORED blockless pair enumerator's `.next` (the
analyzer's inserted `to_a` materializes an Array; `[1, 2].each_with_index` has
the same gap, so it is a whole-corpus rung); (2) the rest of the handle model —
the `String`/`SpStr` split is still observable in a mixed container (the
`Hash#[]=` and `copy_from` clusters); (3) the nilable-parameter model for
`issue_3211`; (4) the nil-extension element model itself
(`test_nil_narrowing_flag_window`); (5) the `Hash#[]=` key/value-kind clusters
from the BUILDFAIL survey.

## NEXT

The STORED blockless pair enumerator: `e = arr.each_with_index` then `e.next`
(and `e.peek`/`e.rewind`) is Ruby's materialized Enumerator, but the analyzer
materializes the stored chain with an inserted `.to_a`, so the emitted value is
an `Array(Tuple(ev, Int32))` and `.next` is a build error — probed on
`[1, 2].each_with_index` AND on a Struct (`test_struct_each_with_index_blockless`
is iteration 882's recorded REFUSED→BUILDFAIL exposure, and its ONLY remaining
obstacle). Cheapest discriminating experiment: emit
`f = [1, 2].each_with_index; p f.class; p f.next` and confirm the inserted
`.to_a`; then make the value-position materialization of a blockless pair chain
answer the runtime `Enumerator` (`cr_emit_with_index_chain`'s
`g->cur_ctx.value && !chain_recv` arm never fires because the inserted `to_a`
makes the node a chain) while keeping the plain `.to_a` terminal for an eager
use. A named refusal is the fallback where the receiver cannot be materialized.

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
