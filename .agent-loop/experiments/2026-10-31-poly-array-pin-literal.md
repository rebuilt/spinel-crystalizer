# 2026-10-31 — a literal handed to a widening parameter is built boxed (1 PASS)

## Hypothesis

`test_array_param_push_beside_user_shift`:

```ruby
def add(list, x); list << x; end
nums = [1, 2]
add nums, "three"
```

The store through the parameter is emitted as `sp_store_any` (the parameter is
poly), but the caller's literal is `Array(Int64)`, so the runtime store's
generic overload has no `Array(Int64), String` instantiation. The analyzer
already knows the array must widen: `LocalVar.poly_array_pin` is set by
`widen_array_sources` when a local's value reaches a parameter an element write
widened (#4480). The C backend honours that pin; the Crystal emitter did not.

## Change

- `cr_literal_store_widens` also answers 1 for a non-empty literal whose local
  has `LocalVar.poly_array_pin`, so the declaration takes the existing
  boxed-carrier spelling (`Array(SpValue)` with each element through
  `sp_box`).
- `cr_recv_pin_kind` reports the same slot as a boxed array (pin 1), so its
  stores and reads use the boxed path.

No new helper and no runtime change: the existing `sp_store_any` overload set
does the work once the caller's carrier is boxed.

## Result

Manifest delta is 4 programs: the target BUILDFAIL→**PASS** (byte-identical to
CRuby: `[1, 2, "three"]`, `["a", :b]`, `[1.5, 2, "c"]`, `2`), and
`test_concat_value_unheld_receiver`, `test_poly_splice_float_array_keeps_integer`
and `test_poly_walk_array_kinds` keep their BUILDFAIL status with changed
emission. No baselined PASS changed status; no new DIFF. Agent gate green;
ledger agree=107 refuse=19 diverge=2.

A fresh survey of the old 363-program BUILDFAIL set at this HEAD reports 16 of
them now PASS and 347 BUILDFAIL; the largest remaining first-error cluster is
still the 4-program concat element-type widening, then the 3+3+2 poly-hash
stores.

## Conclusion

Land it. Expected at HEAD: **PASS 1,343**, BUILDFAIL 346, REFUSED 7,363.
