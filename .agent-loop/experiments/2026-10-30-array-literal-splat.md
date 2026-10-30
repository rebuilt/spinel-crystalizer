# Array-literal splats (iteration 302)

## Hypothesis

The fresh sole-obstacle survey lists `SplatNode` for 23 programs, many of them
`[7, *xs].max` style array literals. Crystal's own array literal accepts a
splat with the same element-type unification Ruby applies, so the emitter only
needs to write the `*`.

## Probe

```
[7, *[3, 4]].max      -> 7      (both languages)
[*[3, 4], 9].max      -> 9
h.dig(*keys)          -> works  (dig is variadic in both)
two(*ks)              -> Crystal rejects: "argument to splat must be a tuple,
                         not Array(Int32)" for a FIXED-ARITY method
```

So the array-literal splat is exact; the CALL splat is only safe for a
variadic callee and is left alone.

## Change

The array-literal emitter writes `*(<expr>)` for a `SplatNode` element beside
the ordinary operands.

## Result

Measured over the 6 programs whose emission changed:

```
REFUSED -> PASS      test_array_literal_splat_keeps_nil
REFUSED -> PASS      test_multi_break_values
REFUSED -> BUILDFAIL test_array_delete_user_eq_return   (equal? on a union)
REFUSED -> BUILDFAIL test_array_literal_minmax_splat    (Int64 | SpValue max)
REFUSED -> BUILDFAIL test_issue_3064                    (Float >= with a String)
REFUSED -> BUILDFAIL test_splat_poly_in_array_literal   (each on nil)
```

The four build failures are the next gap behind the splat, unrelated to it. No
PASS lost; the gate is green. Expected at HEAD: **PASS 1,200**, DIFF 56,
BUILDFAIL 333, REFUSED 6,348.
