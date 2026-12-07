# Bsearch model note — written after the measurement; the emitted helper matches
# `model3.rb` exactly.

Date: 2026-12-06 (iteration n308, item: `Array#bsearch` / `#bsearch_index`).

## Question

`Array#bsearch` / `#bsearch_index` with a block is the largest sole-obstacle
name in the refusal frontier (9 programs whose ONLY untranslatable construct is
a `bsearch` call). Crystal's `Array#bsearch` implements find-minimum only and
demands an `Int32` from the block, so it cannot express Ruby's answer. Which
protocol does CRuby 4.0.9 actually implement?

## Probes (`/tmp/exp/n308/`)

* `rb6.rb` — the mode question. `[1,2,3]`:
  `bsearch { nil }` -> `nil`, `{ false }` -> `nil`, `{ true }` -> `1`,
  `{ |x| x == 2 ? nil : true }` -> `3`, answer sequence `[numeric, true]` ->
  `3`, `[numeric, nil]` -> `nil`, `[true, numeric]` -> `2`,
  `['s', ...]` -> `TypeError: wrong argument type String (must be numeric,
  true, false or nil)`.
  Conclusion: the mode is NOT sticky. Every answer is classified on its own;
  an answer of a different protocol than the first one is read again, not
  forced through the first one's protocol.
* `model3.rb` — sweep of the candidate model against the real methods over
  26 arrays (sizes 0-6, 9, 17; Integer, mixed-random, Float, nil-hole arrays)
  x 60 blocks (numeric comparators in both directions, truthiness, mixed
  numeric/nil/bool answers, NaN, String, Symbol) x {`bsearch`,
  `bsearch_index`}: **cases=12852 mismatches=0**.

## The measured model

```
lo = 0; hi = a.size; candidate = none
while lo < hi
  mid = lo + (hi - lo) / 2
  v = yield a[mid]
  if v is a Number
      v.nan?              -> ArgumentError: comparison of Float with 0 failed
      v == 0              -> HIT: answer a[mid] (bsearch) / mid (bsearch_index)
      v <  0              -> hi = mid        # NEGATIVE searches the LOWER half
      else                -> lo = mid + 1    # POSITIVE searches the higher half
  elsif v is true         -> candidate = mid; hi = mid
  elsif v is false or nil -> lo = mid + 1
  else                    -> TypeError: wrong argument type <Class> (must be numeric, true, false or nil)
end
answer candidate or nil
```

Two facts worth recording because they are the opposite of the usual
description:

1. The sign convention is the FIND-MINIMUM one -- a negative answer searches
   the LOWER half. `a = [0,4,7,10,12]; a.bsearch { |x| x <=> 12 }` is `nil`,
   because the walk visits 7, 4, 0 and never reaches the 12. The block form
   `x <=> key` therefore only answers when the walk happens to land on the key.
   (An earlier harness of mine used the opposite convention and disagreed with
   CRuby on exactly these rows.)
2. `nil` is not an error: it is falsy, like `false`.

## Landed shape

* `src/codegen_crystal.c`: `cr_emit_bsearch_array` emits
  `sp_bsearch_val(<recv>) { ... }` / `sp_bsearch_idx(<recv>) { ... }`; the
  gated helpers are appended next to the other block-taking helpers
  (`sp_sort_cmp`). `g->uses_bsearch_arr` gates them, `g->rb_exc_type = 1` makes
  the emitted program declare Ruby's `TypeError` (Crystal has none).
* Claimed: a receiver emitted as a concrete Crystal `Array` -- `TY_INT_ARRAY`,
  `TY_FLOAT_ARRAY`, `TY_STR_ARRAY` or a user-object array -- with a block, zero
  arguments, no program-defined `bsearch`, and a receiver the nil model does not
  already widen (`cr_recv_nil_assert`). A parameter-bound array IS claimed: the
  reduced `part2.rb` (the whole second half of
  `test/array_bsearch_forwarded_and_boxed`, whose `a` arrives as a method
  parameter and whose calls mix a literal with `[0, :x].take(1)`) emits, builds
  and prints CRuby's eight values. An earlier note here claimed the opposite.
* **The block must not leave the caller's frame.** The helper captures the block,
  and Crystal 1.19.1 rejects each such jump at the *call site*:
  `return` -> "can't return from captured block, use next";
  `yield` -> "can't use `yield` inside a proc literal or captured block";
  `super` -> an error inside the block too. Ruby's `break`, `return`, `yield`,
  `super`, `redo` and `retry` all take the caller's frame, so the gate
  (`cr_block_jumps_out_of_frame`, a depth-limited `cr_node_has_kind` for each of
  those seven node kinds) refuses the whole call. `next` is the block's own
  value in both languages and stays allowed. The first version gated only on
  `break`, and `test/array_bsearch_forwarded_and_boxed` (whose
  `def fwd(&blk) = [1, 2, 3].bsearch(&blk)` body yields) turned into exactly
  that BUILDFAIL; with the widened gate it keeps its named refusal.
* `Array(T?)` (the nil-extension rung) stays refused: measured,
  `test/bsearch_nilable_int_elements`' receiver is a call-bound `Array(Int64?)`
  and the block parameter is `Int64 | Nil`.
* The blockless form (Ruby's `Enumerator` value: `array_bsearch_without_block`,
  `enum_bsearch_each_steps`, `enum_each_block_reads_outer_bsearch`) and a
  yielding method beside a poly call (`bsearch_cruby_steps`) stay refused, so
  each remaining bsearch program names its real next obstacle.

## Result

`test/array_bsearch_find_any` and `test/bsearch_find_any_mixed` build and are
byte-identical to live CRuby 4.0.9 (and match their `.expected`). Manifest
delta is exactly those two programs (2,876 -> 2,878 emitted, 6,283 -> 6,281
refused, no `-` row lost). A 37-program subset (every `*bsearch*` file plus 22
frozen/cause/index canaries) through the corpus harness reports 27 PASS, 9
REFUSED, 1 BUILDFAIL with **12 forward transitions and no regression**: the two
here, and the ten the n301-n307 commits already credited. Full gate green,
ledger `agree=180 refuse=18 diverge=0` with the two new `expect_agree_file`
rows pinning both targets.
