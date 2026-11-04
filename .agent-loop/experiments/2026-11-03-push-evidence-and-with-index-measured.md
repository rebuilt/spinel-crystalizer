# 2026-11-03 (20) — two measured dead ends: the push-evidence widening chain, and `with_index`'s value (no source change)

## A. `value_leaves_logic`: the analyzer chain has TWO missing links

Iteration 586 traced the gap to "`push_escape_widen` → `widen_arg_array` stops at
a block parameter". This turn instrumented the analyzer to find where the chain
actually breaks.

1. A `fprintf` at the top of `push_escape_widen` (`analyze_pass.c`) printed
   **zero** calls for `test/value_leaves_logic.rb` — the store `q << "s"` inside
   `use(q)` never reaches that function at all; the evidence is folded by the
   pass that walks pushes directly.
2. That pass's local branch DOES widen a typed array PARAMETER
   (`lv_set_type(lv, TY_POLY_ARRAY); lv->push_widened = 1`) when the pushed kind
   is foreign, so `q`'s analyzer type becomes the general Array. The gap is
   downstream: the emitted signature for a `TY_POLY_ARRAY` parameter is left
   UNANNOTATED (`def use(q)`, because `cr_map_type(TY_POLY_ARRAY)` has no
   spelling), so Crystal monomorphizes `q` from the call sites, which still pass
   a concrete `Array(Int64)` — and the push fails.
3. The second missing link: the call site is a BLOCK PARAMETER
   (`[...].each { |a| use(a) }`), so even boxing the argument needs the
   block-parameter walk that `widen_arg_array` returns 0 for (`is_block_param`).

So the rung needs (a) the emitter to annotate a `TY_POLY_ARRAY` parameter
`Array(SpValue)` and box its call sites, and (b) the analyzer to widen the block
parameter's source elements. The half-change was reverted; the tree is at HEAD.

## B. `test_enum_with_index_value`: the value now agrees, the enumerator cannot

Implemented and measured: a stored Enumerator's `with_index` answers the
enumerator's own `each` return (the source receiver) — `src.tap { |s|
e.with_index(...) { ... } }`, gated on the receiver being a local whose only
write is a blockless `src.each` and on `src` being a pure read (a literal is
evaluated once, so a literal is allowed too). That fixed two of the three lines
(`v` and `w` both print `[1, 2, 3]`), but the third still differed: `acc` came
out `[]` where CRuby has the three pairs.

The reason is the enumerator REPRESENTATION: Crystal's `[1, 2, 3].each` is a
single-use Iterator, so the second `with_index` on the same `e` yields nothing,
while Ruby's Enumerator re-runs its source. The test comment says the current
model "drains the snapshot", which is exactly the divergence. Fixing it means
making a blockless-`each` enumerator RE-ITERABLE (store the source array, or a
factory), which is a representation change, not a value tweak. Reverted; the tree
is at HEAD.

## Where this leaves the frontier

- `value_leaves_logic`: annotate `TY_POLY_ARRAY` params + box their call sites,
  then widen block-parameter sources (two coordinated emitter/analyzer pieces).
- `enum_with_index_value`: a re-iterable enumerator representation.
- Unchanged counts: PASS 1,520 expected / DIFF 54 / BUILDFAIL 307 / REFUSED 7,276.
