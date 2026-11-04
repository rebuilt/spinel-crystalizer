# 2026-11-03 (21) — a seedless symbol fold answers nil on an empty receiver (+1 DIFF→PASS)

## The row

`test/inject_symbol_root`'s edge block (`make_empty.inject(:+)`) died with
`Unhandled exception: Empty enumerable (Enumerable::EmptyError)`: Crystal's
`reduce` with a block and no seed raises on an empty receiver, where CRuby
answers nil. Three further lines were never reached.

## Three measured pieces

1. **The fold.** A seedless symbol fold (`xs.inject(:+)`, `xs.reduce(&:+)`) now
   emits the gated `sp_reduce_sym_opt(xs) { |a, b| a op b }`, which takes the
   first element as the accumulator and answers nil when there is none. A
   receiver that is a literal with elements and no splat is never empty, so it
   keeps the plain `reduce` and its NON-nil type — measured: routing the
   literal shapes through the helper regressed two baselined PASSes
   (`test_inject_symbol_to_proc`, `test_reduce_symbol_only_method`) with
   `undefined method 'size' for Nil`. A SEEDED fold keeps `reduce(seed)`, which
   already answers the seed on an empty receiver.
2. **The parameter.** The fold's result may be nil, so a callee parameter that
   receives one at a call site is marked nilable — but ONLY when the callee's
   body tests it for nil (`show(label, s)` with `if s.nil?`); an unconditional
   use keeps its concrete type (a broader rule regressed the same two programs).
   A literal-nil argument keeps the older, unconditional rule.
3. **The two-argument String slice.** The seeded-empty line then reached
   `s[-6, 6]`, which CRuby answers nil for and Crystal's `[]` raises on. Ruby's
   `str[start, len]` is nil exactly when Crystal's `[]?` is, so a String/SpStr
   two-argument read under `nil_ok` now emits `[]?`; and an INTERPOLATED
   expression sets `nil_ok` (Ruby renders nil as the empty string), which is the
   context the test's `show` uses.

## Result

`test_inject_symbol_root` is byte-identical to CRuby. The manifest delta is 21
programs; all were re-run through the corpus harness: 20 keep their verdicts
(17 PASS, 3 DIFF) and the target goes **DIFF→PASS** — 0 regressions. The two
programs the first cut broke are PASS again.

Counts at HEAD: PASS **1,521** expected, DIFF 53, BUILDFAIL 307. Owed at the next
adoption: REMOVE `test_struct_index_dynamic` (589) and `test_inject_symbol_root`.
