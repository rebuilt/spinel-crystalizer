# Loop state

Last updated: 2026-11-10 (iteration 881: a mutable-String handle per yielded `each_char`/`each_line` value — 1 REFUSED→PASS)
Base commit: `175e95634` (iteration 880; this commit adds 881)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 881.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,799 at HEAD** (iterations 880
and 881 landed after it); DIFF **32** (0 fixable, 26 structural / 6
environmental, **0 rows owed**); BUILDFAIL **175 at HEAD**; EXITDIFF 2;
BUILDTIMEOUT 0; REFUSED **7,151** (2,008 emitted). Corpus is **9,159**
programs. `test/crystal_corpus_baseline.txt` is re-baselined from that run
(1,797 PASS).

Status (iteration 881, 2026-11-10): **a String-iterator block that hands its
value to a user object now yields a fresh mutable handle (1 REFUSED→PASS).**
The first slice of the mutable-String shared handle model. In
`test/each_line_param_shared_handle` the block stores each yielded line/char in
a user object and then MUTATES it (`part.lines[0] << "!"`), which Ruby observes
because its String is mutable; the definite-String arms yielded Crystal's
immutable String, so iteration 877 kept a named refusal. Now
`cr_block_escapes_param(g, blk)` (this block's single parameter is an argument
of a call on a USER OBJECT) selects the gated `sp_each_char_mut`/
`sp_each_line_mut` helpers (`uses_str_iter_mut`), which yield a FRESH `SpStr`
per value, and `cr_scan_is_spstr` answers the same read as a mutable String
(`cr_read_is_escaping_str_iter_param`), so the callee's parameter is emitted
`String | SpStr` and the boxed element store keeps the handle
(`sp_shovel_boxed` appends in place). A reopened `class String`, a used-position
`break`, and the other iterator arms keep their named refusals. Target
byte-identical to CRuby; manifest delta exactly 1 program (REFUSED→**PASS**), so
no baselined PASS could move; a 19-program `each_line`/`each_char` subset re-ran
5 PASS / 14 REFUSED with 0 regressions. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=109 refuse=18 diverge=2). Counts at
HEAD: **PASS 1,799 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 175 / REFUSED 7,151**.
Recorded in `experiments/2026-11-10-mutable-iter-handle.md`. Next frontier,
evidence-ordered: (1) the rest of the handle model — the `String`/`SpStr` split
is still observable in a mixed container (the `Hash#[]=` and `copy_from`
clusters); (2) Struct's remaining Enumerable surface (`each_with_index`, a
blockless `each`); (3) the nilable-parameter model for `issue_3211`; (4) the
nil-extension element model itself (`test_nil_narrowing_flag_window`); (5) the
`Hash#[]=` key/value-kind clusters from the BUILDFAIL survey.

## NEXT

Struct's remaining Enumerable surface: `each_with_index` and a blockless
`each` on a Struct instance, which the synthesized-method emitter does not
provide (iteration 871 added the block `each`/`each_pair` only). Cheapest
discriminating experiment: emit a Struct program using both forms, build it,
and confirm the missing member list; then synthesize the two methods from the
same member table iteration 871 uses, with a named refusal for the shapes that
cannot be spelled (a non-array-literal `to_h` receiver or a breaking block).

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
