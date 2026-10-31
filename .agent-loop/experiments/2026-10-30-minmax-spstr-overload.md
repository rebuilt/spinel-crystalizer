# min/max over a widened array: the SpStr overload collision (iteration 312)

## Finding

Routing `min`/`max` on a widened array to an `sp_cmp_any`-comparing helper
(`sp_arr_max_any`/`sp_arr_min_any`) fixes the boxed-union case
(`[7, *[]].max`), but the discriminating test for "widened" is not
`comp_ntype == TY_POLY_ARRAY`: the SpStr array of
`[String.new("u"), String.new("v")]` is also typed TY_POLY_ARRAY, and it has a
dedicated `sp_arr_max(a : Array(SpStr)) : SpStr` overload precisely because a
call like `b.min << "1"` mutates the Array's own String. Routing it to the
boxed helper answers an `SpValue` and the append fails to build:

```
test_array_sample_min_max_mutates_element: PASS -> BUILDFAIL
Error: undefined method '<<' for SpValue
```

Neither `nameset_has(&g->spstr_arrays, name)` nor
`cr_pin_has(g, &g->spstr_arrays, recv, name)` excluded it, so the emitted
element kind is not recoverable from those sets at this site. The arm needs the
receiver's EMITTED element type (an `Array(SpStr)` vs `Array(SpValue)`), which
the min/max site does not compute today.

## Result

Reverted (the target program still fails later anyway, at its block-destructured
`bytes.size`), so the rung gains no PASS and would lose one. No source change;
the tree is byte-identical to `1c9f8677d` and the counts hold at **PASS 1,208**,
DIFF 58, BUILDFAIL 347, REFUSED 6,324.
