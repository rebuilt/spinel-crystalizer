# The element-read SpStr fact — measured and reverted (a second seam appears)

Date: 2026-11-01 (iteration 477). Frontier: the element-read SpStr fact named by
iteration 476 (`test/array_concat_capture_identity`: `$strings[0] << "!"`).

## Prototype (reverted)

Three pieces were written and built:

1. `cr_recv_is_spstr_array` answers for a GLOBAL whose single write is an array
   literal with a mutable-String element (`$strings = [+"a"]`);
2. `cr_read_may_spstr` answers for an index read (`[]`) of such a container, so
   the `<<` takes the SpStr mutator dispatch;
3. the global declaration spells `Array(SpStr)` for such a slot (its literal
   already emits `Array(SpStr)`), which is what the setter needs.

With those, the program's `<<` refusal is gone and the emitted program builds
further — until the NEXT seam appears:

```
Error: expected argument #1 to 'SpGlob.objects=' to be (Array(SpValue) | Nil),
not Array(Item)           # $objects = [Item.new(7)]
```

i.e. the same program also stores an array of USER OBJECTS in a global, and the
global slot is declared `Array(SpValue)` while the literal emits `Array(Item)` —
a separate pre-existing gap (`cr_glob_slot_type` versus the literal's own
Crystal type) that the `<<` refusal had been hiding.

## Conclusion

Reverted; no source change, no PASS move (the program cannot pass until the
global OBJECT-array slot is typed from its literal too). The two facts measured
here are sound on their own and are recorded for the next attempt, whose first
step must be the global slot typing: `cr_glob_slot_type` should answer the
literal's own Crystal type for an array initializer (both `Array(SpStr)` and
`Array(Item)`), measured on `test/array_concat_capture_identity` and on a
global-array-of-objects probe before the element-read fact is re-applied.

Tree back at HEAD; build and manifest check green (1821 emitted / 7338 refused).
