# Global array slots from the literal, and the element-read fact — measured, reverted

Date: 2026-11-01 (iteration 478). Frontier: `cr_glob_slot_type` should answer the
literal's own Crystal type for a global ARRAY initializer (iteration 477's
blocker).

## What was built and measured

1. **A non-empty array literal written into a BOXED poly-array slot is boxed**:
   `$objects = [Item.new(7)]` emitted `[Item.new(7_i64)]` into an
   `Array(SpValue)?` setter — a build error the refusal had hidden. The write arm
   now emits `[sp_box(...)] of SpValue` for that slot kind. Correct on its own.
2. **`cr_glob_slot_type` spells `Array(SpStr)`** for a global whose single write
   is an array literal of mutable Strings (`$strings = [+"a"]`), matching the
   literal's type.
3. **The element-read fact** from iteration 477 (an `[]` read of a tracked
   SpStr array may be an SpStr, so `<<` takes the mutator dispatch).

Manifest delta 9 programs, targeted run:

```
test_string_array_reader_value    REFUSED -> PASS
test_string_self_reader_push      REFUSED -> PASS
test_array_concat_capture_identity REFUSED -> BUILDFAIL
test_strh_array_returned_{implicit_begin,parens_body,rescue,return_parens,
                          return_sequence}  REFUSED -> BUILDFAIL   (5)
test_string_callee_reader_store   REFUSED -> BUILDFAIL
```

Two gains but SEVEN REFUSED→BUILDFAIL degradations: the element-read fact fires
for the `strh_array_returned_*` family, whose container is spelled `Array(String)`
at its own declaration (the fact answers from the *tracking* sets, not from the
emitted declaration), so the mutator dispatch now emits `sp_mut_shovel` on a
plain String array. The target program still needs a THIRD seam: its multi-arg
`concat` instantiates the runtime's `sp_concat_n` with a mixed argument list
(`Array(SpStr) | ClearStrings | Int64`), which no single `concat` overload takes.

## Conclusion

Reverted; no source change, no PASS move. Pieces (1) and (2) are sound and are
recorded for the next attempt; piece (3) must key on the receiver's EMITTED
declaration (an `Array(SpStr)` slot — the global/ivar/param pins and the
element-rule locals) rather than on the tracking sets alone, and the target
program additionally needs the mixed-argument `concat` split (the union-receiver
split iteration 428 applied to `<<`/`concat` at the call site).

Tree back at HEAD; build and manifest check green (1821 emitted / 7338 refused).
