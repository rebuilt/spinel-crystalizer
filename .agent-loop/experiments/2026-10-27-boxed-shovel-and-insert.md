# 2026-10-27 — boxed `<<` on a mutable String, and `Array#insert`

Item: the iteration-160 follow-up — the boxed-`SpStr` `<<` gap that blocked the
`Array#insert` arm.

## Hypothesis

`a[0] << "!"` on a value read back out of a boxed array goes through
`SpValue#sp_send` → `sp_scalar_send`, whose `<<` arm accepts a plain `String`
only; an `SpStr` (the mutable buffer) falls into the scalar path and raises
`undefined method '<<' for SpStr`. Ruby's `String#<<` mutates, and a mutable
buffer shared through a container must observe the append, so the SpStr arm must
append IN PLACE (the String arm keeps its out-of-place form, because Crystal's
`String` is immutable).

## Experiment

Emitted `test/string_array_insert_element.rb` and read the failure:

```
sp_store_insert_any(a, 0_i64, s)          # the insert arm (iteration 160)
a[0_i64].sp_send("<<", [sp_box("!")])     # then this raised at run time
```

The emitter already routes a call on a boxed receiver through
`cr_emit_poly_call`'s `.sp_send(...)`, so the fix can live at that CALL SITE
with a conditionally emitted helper instead of editing `sp_scalar_send` in
`crystal_runtime.h`. That matters: the header is emitted into every program, so
a header edit moves all 1,371 emitted hashes; a conditional helper changes only
the programs that append to a boxed value.

## Emitter change

- `sp_shovel_boxed(v : SpValue, x : SpValue)`: `SpStr` appends in place and
  returns the same buffer boxed; anything else delegates to `sp_scalar_send`,
  i.e. exactly the previous behavior for a plain String.
- An `SpStr` overload (`sp_shovel_boxed(v : SpStr, x : SpValue)`) — measured
  necessary: `h[:k] << "y"` on a mutable hash value emits a raw `SpStr`
  receiver (`test_string_returned_arg_stored_unaffected` regressed without it).
- The arm fires in `cr_emit_poly_call` for `<<` with one argument on a boxed
  receiver, and unboxes the result to the node's inferred type like the generic
  dispatch does.
- The `Array#insert` arm from iteration 160 is re-landed with the element-read
  guard: a container-element read with a string-ish argument
  (`rows[i].insert(1, ".")`) is the String/SpStr mutator, not an array store.

## Measurement

Manifest diff: exactly 39 programs (12 PASS, 4 DIFF, 22 BUILDFAIL, 1 REFUSED at
baseline). Corpus run over all 39:

```
3 REFUSED/BUILDFAIL -> PASS   0 PASS regressions   0 other status changes
  test_string_array_insert_element  BUILDFAIL -> PASS   (new this iteration)
  test_issue_2919                   granted at 160, text moved again, still PASS
  test_rescue_value_empty_container granted at 159, text moved again, still PASS
```

`test_string_returned_arg_stored_unaffected` (a baselined PASS) regressed on the
first cut with the SpValue-only helper and was restored by the `SpStr` overload.

## Not fixed by this rung

`test_polyarray_insert_delete_at` still fails, one seam on: `arr = [1, "two"]`
is emitted `Array(Int64 | String)` (a Crystal element union, not the boxed
carrier), so inserting `:mid` has no overload. Widening a mixed literal to
`Array(SpValue)` when a foreign element is stored is the boxed-literal rung, not
this one.

## Conclusion

Landed: +1 PASS (expected adopted-relative PASS 988, BUILDFAIL 304, REFUSED
6,570). The BLOCKERS row for `Array#insert` on a boxed carrier is closed; the
boxed-literal widening is the follow-up.
