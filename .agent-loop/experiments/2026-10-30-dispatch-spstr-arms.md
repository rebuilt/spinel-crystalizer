# The dispatch seam's SpStr arms (iteration 293)

## Hypothesis

The two DIFFs iteration 292 exposed are the dispatch seam reaching the mutable
String wrapper (`SpStr`) with no arm for the call:

- `test_poly_dispatch_mutated_string`: `x.upcase` on a poly value holding an
  SpStr emits `sp_case_op0(x, "upcase")`, whose arms are String and the user
  classes that define the name — the SpStr falls to the generic fallback and
  raises NoMethodError.
- `test_strbuf_object_id`: `h[:k].object_id` on a hash whose value is an SpStr
  emits the boxed dispatch's `.sp_send("object_id", ...)`, which has no
  object_id arm and raises ArgumentError.

## Change

- `sp_case_op0` gains an `SpStr` overload that formats the wrapper's String
  (`sp_case_op0(x.to_s, name)`).
- The boxed-dispatch path claims `object_id` before the generic `.sp_send`: the
  new conditional `sp_object_id_boxed` has SpStr/String overloads (their own
  handle) and an SpValue overload that unwraps the raw value (an SpStr's handle,
  a box's carried object, otherwise the per-kind `sp_object_id`).

Both live in `codegen_crystal.c`'s conditional helper blocks, so the shared
runtime prelude is untouched and the manifest delta stays at the 19 programs
that use these shapes.

## Result

Measured over those 19 programs:

```
DIFF -> PASS  test_poly_dispatch_mutated_string
DIFF -> PASS  test_strbuf_object_id
```

No other transition, no PASS lost; the manifest delta is exactly those 19, and
the full gate (ledger agree=105 refuse=19) is green. Expected at HEAD:
**PASS 1,192**, DIFF 56, BUILDFAIL 327, REFUSED 6,362.
