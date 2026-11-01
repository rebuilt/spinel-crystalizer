# The `Array(SpStr)` local pin for a mutable-string builder — measured, reverted

Date: 2026-11-01 (iteration 447). Follow-on to
`2026-11-01-string-new-mutable-reverted.md` (iteration 446).

## Question

Iteration 446 measured that emitting `SpStr.new("")` for a zero-argument
`String.new` gains two PASSes but degrades two baselined DIFFs to Crystal build
errors. One of them is this seam:

```
test_mutable_str_into_str_array:
  arr = []
  i = 0
  while i < 4000
    s = String.new; s << "item "; s << i.to_s; arr << s
    i += 1
  end
...
Error: no overload matches 'sp_store_any' with types Array(String), SpStr
```

## Measurements

1. The declaration is `arr : Array(String) = [] of String`, emitted by the
   empty-literal pin (`cr_find_pushed_elem` → `cr_array_elem_type`).
   `--emit-types` reports the local `arr` as `str_array`, the builder `s`'s
   WRITE as `strbuf` and every READ of `s` as `string`.
2. `cr_array_elem_type(TY_STRBUF)` answered `"String"` (only the ivar/parameter
   pins spell `SpStr`). Changing it to `SpStr`, and teaching
   `cr_find_pushed_elem` to take `cr_value_is_spstr(argv[a])` as `TY_STRBUF`,
   does NOT move the declaration: both shipped builds still emit
   `Array(String)`.
3. The reason is ORDER. `spstr_locals` is filled as the emitter walks
   statements (`if (cr_value_is_spstr(g, val)) nameset_add(...)` on the write
   node). `arr = []` is emitted BEFORE `s = String.new` in the same block, so
   when `cr_find_pushed_elem` scans the program-wide pushes and asks
   `cr_value_is_spstr(s)` the set does not yet contain `s`, and the element
   stays `String`. (The store arm only avoids `sp_store_any` for a POLY
   receiver, which is why the pre-446 emission looked consistent.)
4. `cr_value_is_spstr` DOES answer 1 for a `String.new` CALL node, so a
   pre-scan over the write nodes would fix the ordering — but it would also
   change what every earlier emission site sees for every builder local in the
   corpus, i.e. a manifest-wide change that a targeted subset cannot validate.

## Conclusion

Reverted; no source change, no PASS move. The seam is a three-piece rung:
(1) a pre-emission `spstr_locals` scan (fixpoint over alias writes, since
`cr_value_is_spstr` itself consults the set), (2) `TY_STRBUF` → `SpStr` in
`cr_array_elem_type` plus the `cr_find_pushed_elem` override, and (3) the
zero-argument `String.new` spelling from iteration 446. The pre-scan touches
every program's emission, so the rung needs a loop-owned **full** corpus run,
not a subset. The transitive `String | SpStr` parameter annotation (the other
446 seam) is the smaller of the two and stays the next frontier item.
