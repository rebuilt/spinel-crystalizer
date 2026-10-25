# 2026-10-24 — core-semantics DIFF clustering (iteration 1)

## Question

`STATE.md` claimed the 13 `fixable` `core-semantics` rows were "likely two or
three causes". `docs/internals/crystal-backend.md` (line ~1631) instead says
"none share one". Cluster them before touching the emitter.

## Method

For each of the 13 keys, emit with `bin/spinel --target crystal`, build with
`crystal build --release`, and diff stdout/exit against CRuby. Script kept in
`/tmp/exp/core-semantics/run.sh`; emitted programs and outputs under
`/tmp/exp/core-semantics/out/`.

Note the corpus key is `test_<basename>` (the runner flattens `test/foo.rb` to
`test_foo`, i.e. `test/<key minus the leading "test_">.rb`).

## Result — one distinct root cause per program

| key | observed divergence | root cause |
|-----|--------------------|------------|
| `test_at_exit_returns_proc` | `NilClass` vs `Proc` | Crystal's `at_exit` returns nil; Ruby returns the Proc. Proc is not a first-class value in this backend (`TY_PROC` is outside the SpValue raw union). Needs a value-model seam. |
| `test_builtins_integer_digits_reopen` | `[5]` vs `[9, 9]` | a runtime-typed (poly) Integer receiver does not consult the program's own `Integer#digits` reopen. Dispatch seam. |
| `test_class_ordering_unrelated_nil` | `false` ×4 vs `nil` ×4 | Crystal `Class#<` answers false for unrelated classes; Ruby answers nil. |
| `test_hash_all_pattern` | 5 of 7 false vs true | `Hash#all?(pattern)` compares key/value against a pattern array; Crystal's native form compares against a Tuple. Runtime helper needed. |
| `test_inject_symbol_op` | 4 of 7 nil | `inject(&:+)` / `reduce(&:+)` kept an empty block; the operator symbol fold only handled the positional `:op` form. **Fixed this iteration.** |
| `test_integer_times_as_expr` | first line empty vs `5` | `5.times { }` in value position is not wrapped in `.tap`: `cr_emit_self_return_wrap`'s Integer-arm gate lists `upto`/`downto` but not `times`. One-condition fix, measured separately (not this iteration). |
| `test_issue_2926` | `10.0` vs `10` | poly `.round(ndigits)` on an Integral value answers Float. Runtime numeric dispatch. |
| `test_issue_3067` | `0.0`/`0.0` vs `nil`/`nil`, one line missing | Float `Range#bsearch` returns the block's value, not Ruby's true/false/nil protocol. Runtime. |
| `test_loop_bounded_index_read` | IndexError at the growing array | `g[k + 3] = v` on a Crystal `Array(Int64)` raises past the end; Ruby fills with nil. A typed nil-padding store is a representation change. |
| `test_masgn_const_array_unless_index` | IndexError at `LUT[5]` | constant-array reads emit Crystal `[]`, which raises out of range and mis-reads `-1` (Crystal returns nil); Ruby returns nil / counts from the end. |
| `test_send_setter_returns_method_value` | `16` vs `8` | assignment syntax `c.x = 8` must evaluate to the RHS; the writer returns 16. The analyzer folds `send(:x=, v)` and `x = v` into one node, so the emitter cannot distinguish them (documented as not-landed in the P22u notes). |
| `test_zip_block_unrelated_method` | IndexError | Crystal's `Enumerable#zip` raises when an argument array is shorter than the receiver; Ruby pads nil. Reproduced standalone (`[1,2].zip(Array(Int64).new)` raises). |
| `test_zip_range_stops_at_receiver` | OverflowError, no output | the emitter materializes the Range argument (`10.upto(Float::INFINITY).floor.to_i`) before zip; Ruby's zip reads it lazily. |

## Conclusion

The docs were right: 13 programs, 13 distinct seams. There is no shared
"core-semantics" fix. The cheapest honest wins are single-name/single-shape
gaps; the largest is a family only by accident (several `zip`/array-index
shapes each need their own runtime semantics).

## Chosen item: the operator-symbol fold in its block-argument spelling

`inject(&:+)` / `reduce(seed, &:+)` reaches the emitter as a
`BlockArgumentNode` wrapping a `SymbolNode` (spinel's textual `&:sym` lowering
deliberately leaves operator symbols for the arith fold path). The Crystal
emitter's operator-symbol fold only accepted the positional `:op` argument, so
the block form fell through to `cr_emit_block`, which emitted an empty block
(Crystal answered nil, or the build failed on the empty reduce).

Fix: in `cr_emit_call_special`, when `reduce`/`inject` has a
`BlockArgumentNode` whose expression is a `SymbolNode`, treat that symbol as the
operator argument of the existing literal fold. Seeding loop length becomes
`argc` for the block spelling (all arguments are seeds) and `argc - 1` for the
positional one (the last argument is the symbol).

Measured on the 30 `inject*`/`reduce*`/`fold*` test files (`crystal_corpus.sh`
subset, 8 jobs):

```
PASS 9   DIFF 1   BUILDFAIL 2   REFUSED 18
```

Transitions against `test/crystal_corpus_baseline.txt`:

- `test_inject_symbol_op` DIFF → PASS
- `test_inject_symbol_to_proc` BUILDFAIL → PASS
- `test_inject_symbol_root` BUILDFAIL → DIFF: it now builds and reaches
  `make_empty.inject(:+)`, a *positional* seedless symbol fold over an empty
  array, which Crystal's `reduce` raises on and Ruby answers nil with. That is a
  separate pre-existing gap (nil-widening typed fold), exposed but not caused by
  this change. No baselined PASS moved.

Emission manifest diff: exactly the three `test_inject_symbol_*` hashes.
