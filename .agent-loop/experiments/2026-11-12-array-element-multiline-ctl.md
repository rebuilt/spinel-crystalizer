# 2026-11-12 — a multi-line `if` as an array element, and a poly read that
# reaches a program class's `[]`

Item: `test/poly_index_boxed_range` (BUILDFAIL at iteration 949).

```ruby
class Box
  def [](key) = "box #{key.inspect}"
end
def pick(i)
  case i
  when 0 then "abcdef"
  when 1 then [1, 2, 3, 4]
  else Box.new
  end
end
def cut(found) = [found ? 2 : 1, "x"].first
[0, 1, 2].each do |i|
  r = pick(i); c = cut(i != 1)
  p r[c..]; p r[..c]; p r[1]
end
```

## Measurements

1. At HEAD the emitted program had an EMITTED-SYNTAX error (not a type gap):
   the array literal `[found ? 2 : 1, "x"]` is emitted as a multi-line
   `if ... end` with no parentheses, so Crystal reads the following `, "x"` as
   an error (`expecting token ']', not ','`). `cr_emit_arg` already wraps a
   multi-line control form (`cr_is_multiline_ctl`), and `cr_emit_operand` —
   the array-element/hash-value/operator-operand emitter — did not.
2. Fixing only that, the program BUILT and then failed at run time in two
   places: `p r[1]` printed `'b'` (Crystal's `String#[]` with an Integer
   answers a `Char`; Ruby answers the one-character String), and the
   `Box.new[c..]` line raised the poly-slice helper's ArgumentError
   (`sp_poly_slice`'s catch-all raised instead of calling the receiver's own
   `[]`).
3. A hand patch proving the smallest set of pieces: an `sp_poly_at(x, i)`
   helper with a run-time `case` (`String` → Ruby's one-char String, `Array` →
   its element/nil, `Nil` → nil, else `x.responds_to?(:[]) ? x[i] : raise`), a
   `sp_poly_slice_dyn` helper for the same shape with a Range index, and the
   emitter routing to them only when a program class in the union may answer
   `[]` (the program defines `[]`). With those three, the emitted program is
   byte-identical to CRuby (and to `test/poly_index_boxed_range.rb.expected`).
4. The existing `sp_poly_slice` catch-all lives in the UNCONDITIONAL prelude
   (`src/crystal_runtime.h`, whole-predule text) and would have changed every
   emitted `.cr`; it also cannot name `SpNamedError`/`sp_ruby_class_name`,
   which are gated. So the dynamic form is a separate GATED helper
   (`uses_poly_slice_dyn`) emitted where `sp_aref_any` is, instead of an edit
   there. `sp_poly_at` likewise is gated (`uses_poly_at`).
5. The union-dispatch gotcha measured on the way: an unconstrained
   `def sp_poly_at(x, i)` aliasing `x` and calling `x[i]` receives the WHOLE
   union when overloads are also defined, and then `sp_box` rejects
   `Char | Int64 | String`; the single-def `case x when String/Array/Nil/else`
   spelling narrows correctly and is what landed.

## Result

`test/poly_index_boxed_range` BUILDFAIL → **PASS**, byte-identical to CRuby.
Manifest delta is exactly 8 programs: the target (the three new arms) plus 7
programs that already had a multi-line control form in an array/hash element
position (`test_array_dig_splat_trailing_keys`, `test_dig_recv_hold_rest`,
`test_poly_binop_arm_fills_default`, `test_poly_value_dig_recv_hold`,
`test_range_index_unbounded_receiver`, `test_share_strings_boxed_cond_order`,
`test_poly_aset_bool_into_typed_int`). All 8 were re-run through the corpus
harness: 7 PASS held, the target gained, `test_poly_aset_bool_into_typed_int`
stays BUILDFAIL (its own unrelated seam). 0 regressions, 0 new DIFF.
