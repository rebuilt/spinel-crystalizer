# 2026-11-20 — `<<` on an UNANNOTATED poly def parameter (n17)

Item: frontier (1) from n16 — `test/shared_handle_arg_keeps_object.rb`
part (d), BUILDFAIL `expected argument #1 to 'Array(SpValue)#<<' to be
SpValue, not String`.

## Hypothesis

`module Helper; def self.open_into(io) = (io << "<div>"; nil); end` has two
call sites: `Helper.open_into([])` (the empty literal emits the boxed carrier
`Array(SpValue).new`) and `Helper.open_into(io)` from `h`, where `io` is the
`String | SpStr` handle parameter. Crystal type-checks the unannotated def
body PER CALL-SITE INSTANTIATION, so the body's literal `io.<<("<div>")`
must compile for `Array(SpValue)` (where it fails — the element must be an
`SpValue`) as well as for `String | SpStr`. The prelude already owns
`sp_shovel_any` (unconditional): `Array(SpValue)` boxes, `Array(T) forall T`
passes through. If the helper gains a `String | SpStr` overload that appends
through `sp_str_shovel`, routing THIS shape (push of a String-ish value on a
receiver that is a read of an unannotated POLY parameter) through the helper
should build every instantiation with Ruby's answer.

## Experiment

```
bin/spinel --target crystal test/shared_handle_arg_keeps_object.rb -S > prog.cr
crystal build --release prog.cr                # HEAD: the build error above
# hand-patch prog.cr (p2.cr): body line -> sp_shovel_any(io, "<div>")
# and add to the emitted sp_shovel_any set:
#   def sp_shovel_any(s : String | SpStr, v) : String | SpStr
#     sp_str_shovel(s, v)
#   end
crystal build --release -o p2.bin p2.cr && ./p2.bin
```

Result: builds; output is BYTE-IDENTICAL to `test/shared_handle_arg_keeps_object.rb.expected`
(`65 / [66, 66] / ["ab!", "q", "ab!"] / ["", "AB"]`). A single union overload
suffices: a `String` or `SpStr` instantiation is a subtype of the union
restriction, and the Array instantiations keep the two existing overloads.

## Rejected variants

- Rerouting ANY `<<` on a TY_POLY receiver: an annotated `String | SpStr`
  parameter is claimed by the String-mutator arms above (they keep Ruby's
  in-place mutation); `sp_str_shovel`'s String arm COPIES, so pulling such a
  site down here could turn a build error into a silent no-op. The gate
  therefore requires `cr_recv_is_poly_param` AND excludes
  `cr_param_is_spstr` (the annotated parameters).
- Adding the overload to the unconditional `CR_RUNTIME` would re-hash every
  emitted program for one shape; the overload is gated behind a new
  `uses_shovel_any` flag instead (`sp_str_shovel`, which it calls, is already
  unconditional).

## Conclusion

Land the arm (after the container-element `sp_shovel_any` arm) + the gated
overload. Argument gate: TY_STRING / TY_STRBUF / `cr_value_is_spstr` —
Integers and Arrays keep their current path.
