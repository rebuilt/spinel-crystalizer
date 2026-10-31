# A literal receiver concatenated with a nilable array is widened (iteration 336)

## Finding

`[2].concat([1, nil])` is `[2, 1, nil]` in Ruby — the receiver grows to hold the
nil. The emitted `Array(Int64)#concat(Array(Int64?))` does not build: Crystal's
`concat` copies through `(@buffer + index).copy_from(other.to_unsafe, …)` and the
element types must match. Three programs stopped here (one of them the
multi-argument `concat` program of iteration 334).

## Fix

A LITERAL receiver has no declaration to widen, so the literal itself can be
spelled with the widened element type:

```crystal
p ([2_i64] of Int64?).concat([1_i64, nil])       # [2, 1, nil]
p (["s"] of String?).concat(["t", nil])          # ["s", "t", nil]
p ([1.5] of Float64?).concat([nil, 2.5])         # [1.5, nil, 2.5]
```

Probed against CRuby for Int64?, String? and Float64?, single-argument and
multi-argument (the latter through `sp_concat_n`). The arm fires only when the
receiver is an `ArrayNode` literal of a known scalar kind AND an argument's
analyzer type differs from it; a non-literal receiver keeps its declaration and
the old spelling (widening a declared local is the nil-extension rung).

## Result

Manifest delta is exactly one program: `test_typed_array_concat_poly_arg`
BUILDFAIL→**PASS**. The other two concat BUILDFAILs have non-literal receivers.
No new DIFF. Expected at HEAD: **PASS 1,242**, DIFF 66, BUILDFAIL 326,
REFUSED 6,303.
