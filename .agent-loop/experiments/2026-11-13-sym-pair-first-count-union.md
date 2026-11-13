# 2026-11-13 — `&:sym` over a two-value chain: the packed pair's element is a UNION

Iteration 18 (loop iteration 969). Item from STATE `## NEXT`
(`test_symbol_proc_pair_block_locals`, the `symbol_proc_pair_block_locals`
residual of iteration 721).

## Hypothesis (from the handoff)

The desugar `enum_hop_yield_view` reshapes `e.map(&:first)` over a two-value
chain into `{ |__spa| x = __spa[0]; __spa.size > 1 ? x.first(__spa[1]) : x.first }`.
For an Enumerator over `each_with_index` pairs the emitted pair is a
heterogeneous Array literal `[element, index]`, so `__spa[0]`/`__spa[1]` both
have the union type `Array(Int64) | Int64` and `Array(Int64)#first` wants an
Int. The handoff expected the emitter to cast the two reads to "the element
types the analyzer already knows".

## Probe

`bin/spinel --emit-types test/symbol_proc_pair_block_locals.rb` shows the
analyzer does NOT know them: the `run(e)` parameter is `enumerator` (rbs
`untyped`), the sym-proc parameter `_spx__bp3run_7` is `poly`, and the `first`
CallNode is `poly`. So no static cast is available at the emitter.

Crystal probes (`/tmp/exp/sympair/p/`):

- `x = pair[0]; x.first(pair[1])` on `Array(Array(Int64) | Int64)` fails
  (`undefined method 'first' for Int64`, then the argument error).
- `x.as(Array)` and `n.as(Int)` COMPILE on the union (a restriction to the
  general kind, not the exact type) — that is what the hand-patched file used,
  but the emitter cannot name the kinds either.
- `case x when Array ...` + `n.is_a?(Int)` narrows a free type variable, so a
  RUNTIME helper can dispatch the union.

A first attempt (a new poly `first(n)` arm emitting `sp_first_n_any(x, n)`)
made the target byte-identical to CRuby but regressed four baselined PASSes
(`test_boxed_endless_float_step`, `test_boxed_range_iterators`,
`test_cycle_boxed_receiver_reader_owner`, `test_step_nil_limit_boxed_recv`): the
receiver is a runtime `Enumerator`/`Range` there, which the new helper's
`when Array`/`when Hash` arms did not cover, and one receiver carried a block
(the helper call was malformed). The same run also exposed
`test_poly_attr_reader_shadows_builtin` (BUILDFAIL→DIFF) by adding a generic
`sp_first_any(x)` arm for every poly-any program.

## Conclusion / landed shape

Reuse the EXISTING `sp_arr_head`/`sp_arr_tail` arm (it already parentheses the
receiver and its `else` arm calls `a.first(n)`, which is what works for an
Enumerator/Range) and teach only its COUNT about the union:

- `sp_first_count(n)` narrows the count (Int/Float truncation, Ruby's
  `no implicit conversion ... into Integer` TypeError text) and
  `sp_arr_head(a, n)` uses it; the arm's gate now also accepts a TY_POLY/
  TY_UNKNOWN count for `first` (the desugar's `__spa[1]`).
- `sp_arr_head`'s `else` arm narrows a UNION receiver with
  `a.responds_to?(:first)` (an Array, an Enumerator, a Range take it; Ruby's
  NoMethodError otherwise).
- `sp_first_any`'s generic UNION arm is emitted only when a poly `first` call's
  receiver is not a boxed SpValue (`uses_first_any_union`), so a boxed value's
  own `first` reader stays the build error it was (no BUILDFAIL→DIFF exposure).

Manifest delta is 27 programs; all 27 were re-run through the corpus harness:
`test_symbol_proc_pair_block_locals` BUILDFAIL→PASS (byte-identical to CRuby)
and no other status changed.
