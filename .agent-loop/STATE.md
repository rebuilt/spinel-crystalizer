# Loop state

Last updated: 2026-11-10 (iteration 884: foreign-kind `param[i] = v` store boxes the caller's array literal — 1 BUILDFAIL→PASS)
Base commit: `0c893d99d` (iteration 883; this commit adds 884)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 884.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,802 at HEAD** (iterations 880,
881, 882, 883 and 884 landed after it); DIFF **32** (0 fixable, 26 structural /
6 environmental, **0 rows owed**); BUILDFAIL **174 at HEAD**; EXITDIFF 2;
BUILDTIMEOUT 0; REFUSED **7,149** (2,009 emitted). Corpus is **9,159**
programs. `test/crystal_corpus_baseline.txt` is re-baselined from that run
(1,797 PASS).

Status (iteration 884, 2026-11-10): **a foreign-kind `param[i] = v` store boxes
the caller's array literal (1 BUILDFAIL→PASS).** `def put(h, i, v); h[i] = v; h;
end` is emitted with `h`/`v` untyped, so each call site instantiates it for its
own argument types and the store goes through the unconditional
`sp_hash_store_any`; the generic overload's fall-through arm is `hh[k] = v`,
which cannot type-check when the receiver union holds a typed `Array(Int64)` and
the value is a String. Ruby widens the container in place and Crystal cannot
widen a typed `Array(T)`, so the widening moved to the CALLER:
`cr_scan_array_store_boxing` walks every call whose argument is a FRESH
non-empty array literal, finds a `[]=` in the callee whose receiver is a local
read of that parameter, and — when the store's value resolves (through a
parenthesised sequence) to another callee parameter whose type at THIS call site
has a concrete spelling matching no element of the literal — marks the literal,
which the `NK_ArrayNode` arm then spells `([sp_box(e0), …] of SpValue)`. A call
site whose kinds agree keeps its concrete spelling, so nothing that builds today
changes shape: the manifest delta is exactly one program
(`test_array_aset_boxed_index_widens`, BUILDFAIL→PASS byte-identical to CRuby)
and a 7-program `*aset*`/store/push subset shows exactly that transition. The
hash twin was measured and deferred (hand-boxing only the inner `:attrs` literal
still fails `undefined method '[]=' for Symbol`, because the store's receiver is
a `Symbol | Hash(SpValue, SpValue)` union) — the parked boxed-container model.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,802 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 174 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-array-store-call-site-boxing.md`. Next frontier,
evidence-ordered: (1) the hash half of the store cluster — the DIRECT form
`block[:attrs]["y"] = "2"` needs the outer literal boxed plus an unboxing
element read (boxed-container model), while `test_string_hash_alias_block_param_store`
may be reachable through the existing `cr_mark_hash_box` LOCAL path since its
receiver is a local bound to a literal; (2) the nilable-parameter model for
`issue_3211`; (3) the nil-extension element model itself
(`test_nil_narrowing_flag_window`); (4) the Time-in-container readers
(`test_time_in_container_accessors`, behind the parked `Time#to_r` Rational
debt).

## NEXT

`test_string_hash_alias_block_param_store` (BUILDFAIL: `expected argument #2 to
'Hash(Symbol, Array(SpValue))#[]=' ... not String`, again the
`sp_hash_store_any` fall-through). Its receiver is a LOCAL bound to a hash
literal (`options = { dirs: [] }`) that another name aliases (`g = options`),
so unlike the two `block[:attrs]` programs the literal is reachable through the
existing `cr_mark_hash_box` LOCAL path (`hash_box_locals`). Cheapest experiment:
emit the program, hand-patch `options = { sp_box(:dirs) => sp_box(Array(SpValue).new) }`
(the local boxed) and the read/store sites, `crystal build`, and diff against
CRuby; if the boxed local works, gate the mark on the observed store evidence
(`g[:dirs] = g.delete(:name)` storing a foreign kind into a boxed-local's
element). If the reads need an unboxing element arm, park it under the
boxed-container model next to `test_hash_store_via_local_from_param_element`
and take the nilable-parameter model for `issue_3211`.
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
