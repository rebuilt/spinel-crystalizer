# A comparator block's loose answer goes through Ruby's rb_cmpint (iteration 921)

Item: `test/sort_block_nil_compare.rb` (BUILDFAIL at the 920 HEAD).

## Hypothesis

Iteration 919's fold moved the program past the nil-answer seam to
`expected block to return (Int32 | Nil), not (Int64 | String | Nil)` at the
first `sp_sort_cmp([3, 1, 2]) do |a, b| src[1] end`. The block's answer is a
mixed-literal element read (`src = [1, nil, "s"]`, index 1), typed
`Int64 | String | Nil`, which the emitted `Int32?` restriction rejects.

Ruby's rule is `rb_cmpint` applied to the block's ANSWER, not an Integer-only
contract:

- nil → `ArgumentError: comparison of A with b failed` (the element pair);
- an Integer IS the comparison;
- a Float is its sign; a NaN fails like nil;
- any other kind is compared with 0 (`val > 0`), so a String raises
  `comparison of String with 0 failed`, a Symbol the same with Symbol, a Bool
  or an Array raises `NoMethodError`.

## Commands / results (in /tmp/exp/sort-boxed)

- Emit + build of the target: the build error above; the emitted read is the
  raw union (`src[1_i64]`), no cast.
- CRuby 4.0.9 probe (`probe.rb`): `sort { "s" }` → `ArgumentError: comparison of
  String with 0 failed`; `sort { 0.0 }` → order preserved; `sort { :x }` →
  `comparison of Symbol with 0 failed`; `sort { nil }` →
  `comparison of Integer with 2 failed`; `sort { true }` / `sort { [..] }` →
  `NoMethodError: undefined method '>' …`; `sort { 2**40 }` and a negative
  Bignum both just order by sign.
- Crystal probe (`p1.cr`): `def h(a : Array(T), &block : (T, T) -> U) forall T, U`
  accepts the union-answering block; inside, `r.is_a?` arms narrow and the
  residual `else` needs no `>` when every union member is covered. The probe
  answered the target's two lines byte-identically to CRuby.
- After the helper change the target still failed once: the second line
  `[(b <=> a), "x"][0_i64].as(Int64)` — the mixed-literal cast spelled Int64
  because the analyzer types `<=>` as TY_INT, while Crystal's `<=>` answers
  Int32 ("can't cast (Int32 | String) to Int64"). Spelling the selected
  element's own Crystal type (`Int32` for a `<=>` call) fixed it; no PASS can
  regress because that cast could never have compiled before.

## Conclusion / landed

- `sp_cmp_int(r, x, y) : Int32 forall U` implements the rb_cmpint surface
  above (nil/Float-NaN → `sp_cmp_fail`, Integer sign, String/SpStr and Symbol
  raise Ruby's comparison ArgumentError, residual `r > 0` sign).
- `sp_min_cmp`/`sp_max_cmp`/`sp_sort_cmp`/`sp_sort_bang_cmp` take
  `&block : (T, T) -> U` and route the answer through it.
- `cr_masgn_elem_cast` and `cr_fresh_literal_elem_ty` spell a selected `<=>`
  element `Int32`.

Measured: target BUILDFAIL→PASS byte-identically; manifest delta is 7 programs
(the target, 919's, and five comparator/mixed-literal users), all re-run —
`test_comparator_block_arity` BUILDFAIL→DIFF (its one-parameter
`sort { |x| x.length }` is an INCONSISTENT comparator, so CRuby's qsort order
is algorithm-defined: CRuby `["ccc", "a", "bb"]`, Crystal
`["bb", "a", "ccc"]`; inventory row added, family `sort-order`, structural),
the other four PASSes held, `test_poly_user_relop_no_coerce` BUILDFAIL held.
