# 2026-10-28 — the `eql?` rung built end-to-end: 4 DIFF, 0 PASS

Follow-up to iteration 196. This time **all four pieces** were implemented:

1. `eql?` always translates (Crystal defines it on nothing), so a poly-typed
   parameter reaches the helper;
2. `sp_eql` unboxes an `SpValue` operand (`a = a.raw if a.is_a?(SpValue)`);
3. an Array arm in `sp_eql` (size, then element-wise with class strictness);
4. `Array#uniq` routes through a new `sp_uniq_eql` (Ruby compares with
   `eql?`+hash, so `[1.0, 1].uniq` keeps both, while Crystal's `==` collapses
   them; first occurrence and order preserved).

## Result

The four programs: **4 DIFF, 0 PASS**.

- `test_array_eql_strict` — line 9 `u([2.0, 2])` still answers `[2.0]`: the
  `uniq` call goes through a POLY parameter (`def u(a); a.uniq; end`), and the
  arm that routes to `sp_uniq_eql` only fires for a statically array-typed
  receiver, so the native `uniq` runs.
- `test_array_eql_to_ary_operand` — Ruby's `Array#eql?` coerces an Array operand
  through `to_ary`; the backend models neither the coercion nor the resulting
  cross-kind comparison, so line 1 answers false where Ruby answers true.
- `test_boxed_range_eql`, `test_boxed_range_eq_float_range` — the boxed
  mixed-literal Range read (the union-container rung).

Refusing the poly shapes to keep the first two BUILDFAIL does not help either:
their receivers *are* poly, so the refusal blocks the array programs too.

## Conclusion

Reverted (`git checkout src/codegen_crystal.c`; `bin/spinel` rebuilt). The rung
is blocked on two facts that are bigger than it: a poly-receiver path for
`uniq`/`eql?` (the emitted container kind, not the analyzer kind) and Ruby's
`to_ary` coercion. `STATE.md` now says **stop retrying this rung** until those
exist. Counts unchanged: PASS 1,039 adopted (1,040 expected at HEAD), DIFF 71,
BUILDFAIL 319, REFUSED 6,509.
