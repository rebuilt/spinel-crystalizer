# A user class named like a Crystal stdlib generic (iteration 292)

## Hypothesis

The largest remaining *mechanical* refusal bucket is `a class named 'X' (a
Crystal stdlib type of the same name is a generic and cannot be reopened)`:
42 sole-obstacle programs, 37 of them naming `Box` (Crystal has `Box(T)`).
The emitter already solved the identical problem for a class named `Value`
(emitted `Sp_Value`); the same mangling should work for `Box`, since a mangled
class is an ordinary user class to the code that follows it.

## Change

- `cr_class_type_name` spells `Box` as `Sp_Box` (beside `Value`).
- The class constant read, a `Box::CONST` path prefix, and
  `cr_emitted_class_name` (the type position used by `is_a?(Box)` /
  `instance_of?(Box)` / a `rescue` clause) use the mangled spelling.
- `Box` left the CR_STDLIB_GENERICS refusal list.
- The difference ledger's `class Box` case pinned the old refusal; it now pins
  the behavior (`expect_agree`: a Box-named class with an attr answers its
  value), because the refusal it described no longer exists. The old case also
  printed a bare object, whose address no comparison can match.

## Result

Measured over the 40 programs whose emission changed (37 newly emitting + 3
changed):

```
REFUSED -> PASS       20
BUILDFAIL -> PASS      1   (test_param_ptr_from_callee_slot)
REFUSED -> BUILDFAIL  15
REFUSED -> DIFF        2   (poly_dispatch_mutated_string, strbuf_object_id)
```

The 15 build failures are the next gap behind the class (a nil `size`, a
class-method dispatch, `Sp_Box.new` arity); the 2 DIFFs are the boxed-dispatch
seam (`sp_case_op0` has no `upcase`/`object_id` arm for an SpStr). Both are
visible and are recorded for the next re-baseline. Net: **+21 PASS**, BUILDFAIL
314→327, DIFF 56→58, REFUSED 6,399→6,362. The full gate (with the updated
ledger) is green. Expected at HEAD: **PASS 1,190**.
