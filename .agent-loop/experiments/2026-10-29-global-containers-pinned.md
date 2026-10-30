# Global containers are pinned carriers (iteration 265)

## Question

After iteration 264 the global slot of a poly container is the naked
`Array(SpValue)` / `Hash(String, SpValue)`. Three programs whose first error was
`SpGlob.*=` now build but still fail at the element: `$a[0] << "!"`,
`$b.each { |y| y << "?" }` and `$fields["a"] << "x"` — the container is boxed,
but the emitter does not know the global read is a pinned carrier, so the element
read/boxed-shovel arms do not fire and `sp_hash_store_any`'s generic branch
stores a raw value into an `SpValue` slot.

## Probe

```sh
bin/spinel --target crystal test/string_array_global_push.rb -S
#   SpGlob.a.not_nil![0_i64].<<("!")        # undefined method '<<' for SpValue
```

`cr_recv_pin_kind` answered 0 for a global read, so `cr_recv_boxed` did not
recognise `$a[0]` as an SpValue. Answering 1/2 from the slot's container kind
makes the boxed `<<` arm fire (`sp_shovel_boxed`, which appends in place through
the SpStr and re-boxes) and the hash store box. Two more seams followed:

- a bare empty container written into a concrete slot (`$fields = {}` emitted
  `Hash(SpValue, SpValue).new` into a `Hash(String, SpValue)?` slot) now takes
  the slot's spelling;
- a statement-position hash store on a global with a K-V slot is a typed
  `h[k] = sp_box(v)` (the dispatcher's else branch stored the raw value), and
  only `Hash(SpValue, SpValue)` boxes its keys on a read.

`test_inherited_self_boxed_class` then built and DIFFed on `x.class.to_s` for a
boxed element: the dispatch seam has no `class` arm. `.class` on a boxed value
now goes through a conditional `sp_class_of_boxed` (it unboxes the box before
the unconditional name shim, which would otherwise render `SpBox`), so it PASSes
too.

## Measurement

Manifest delta is 11 programs (the global ones). A targeted corpus run over all
16 global programs reports 8 PASS (the four iteration-264 conversions plus these
four: `test_string_array_global_push`, `test_string_global_array_each_mutation`,
`test_string_global_hash_element_mutation`, `test_inherited_self_boxed_class`)
and 8 BUILDFAIL; no DIFF, no baselined PASS lost. The three string programs are
ones the C backend deliberately refuses (it cannot share a mutable String
through a global); the Crystal boxed carrier preserves the identity, so they
match CRuby.

Expected at HEAD: **PASS 1,134**, DIFF 64, BUILDFAIL 315, REFUSED 6,424.
