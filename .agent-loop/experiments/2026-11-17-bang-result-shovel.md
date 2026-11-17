# 2026-11-17 (iteration 15): `r << x` where `r` is a bang mutator's answer

## Item

The handoff's Item A (`route_object_ivar`) and then Item B's first fallback
slice (the ivar-append family) were measured first; both are multi-seam, so the
item moved to Item B(ii), the two `string_bang_result_*` programs.

## Measurement 1: Item A's `route_object_ivar` (mixed-literal array)

Command:

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/route_object_ivar.rb -S >/dev/null
```

One refusal: `method '<<' is not available on this receiver` at
`labels[0] << "!"`. The emitted declarations (with the `<<` line replaced by a
print, so the file emits) are

```crystal
class Object
def label()
  sp_ivar_get_dyn((self), :"@label")
end
end
labels = [objects[0_i64].as(Labelled).label(), objects[1_i64].as(OtherLabel).label()]
```

i.e. the first element is a boxed `SpValue` (the dynamic-ivar read of a
poly/unknown ivar), the second an `SpStr`. `labels` is therefore a heterogeneous
`Array(SpValue | SpStr)`, not an `Array(SpStr)`: the carrier is the parked
boxed-container model, exactly as the handoff predicted. Conclusion: Item A's
remaining shapes (method answer, mixed literal, global slot, String literal
receiver) each need a carrier model, not an element-arm widening.

## Measurement 2: Item B(i), the ivar-append family

`test/ivar_append_accumulator`: the single refusal line is the CHAIN
`@out << i.to_s << ","` (line 11); a single `@out << x` already emits
`sp_mut_shovel(@out, x)`. Hand-patching the emitted program (chain rewritten as
two `sp_mut_shovel` statements, then as the nested `sp_str_shovel` the emitter
would produce) builds and runs, and

- `@tail = v.upcase; n.times { @tail << "!" }` prints `"AB"` where CRuby prints
  `"AB!!!"` — a String transform's result is a FRESH MUTABLE String in Ruby,
  while this backend's definite-String transform is the immutable value, so the
  `sp_mut_shovel` generic arm (non-SpStr -> nil) silently drops the appends.
  Measured directly: `v = "ab"; t = v.upcase; t << "!"` still refuses, and a
  hand-written `@tail = String.new` slot prints `"AB"` for the same reason.
- With the chain rewritten so the program emits, the build then fails at
  `d.out.sub("0", "X")`: an `attr_reader` over an SpStr ivar answers
  `String | SpStr`, which has no Crystal `sub`.

So the family needs (a) the chain arm, (b) a "String transform result is
mutable" model, and (c) the reader-union dispatch. Not one item.

`test/hash_value_into_appended_ivar`: the emitted slot is `@label : String?`
and the setter's parameter is `value : String` — the hash literal
`{ "label" => +"Ada" }` does not mark its values, so the block parameter loses
the handle and the ivar is a plain String. That is the hash-value counterpart of
the `Array(SpStr)` carrier. Also multi-seam.

Conclusion: park Item B(i) and take Item B(ii).

## Measurement 3: Item B(ii)

`test/string_bang_result_mutation`:

```ruby
s = +"ab "
r = s.strip!
r << "Z"
p s          # CRuby: "abZ"
```

`r`'s only write is a bang answer; `SpStr#strip!` returns `self` (the same
handle) when it changed something and `nil` when it did not, so `r`'s emitted
type is `SpStr?` and the append must (i) run on the handle when non-nil and
(ii) raise Ruby's `NoMethodError: undefined method '<<' for nil` otherwise.
`sp_nil_recv(r, "<<")` is exactly (ii), and `sp_str_shovel` on the returned
`SpStr` is (i). `test/string_bang_result_second_name` is the same shape with an
alias (`t = s; r = t.strip!`).

## Change

- `cr_local_binds_bang_answer(g, recv)` — a read whose single write in its
  scope is a `cr_spstr_bang_answer` call.
- `cr_emit_call_special` claims `<<` (one argument, no block, no user-defined
  method) on such a read and emits
  `sp_str_shovel(sp_nil_recv(<read>, "<<"), <arg>)`, gated on
  `uses_nil_recv`/`uses_no_method_error`.

## Validation

- both programs build and are byte-identical to CRuby (`diff -u` empty);
- the nil arm was probed: `s = +"ab"; r = s.strip!; r << "Z"` prints
  `NoMethodError` / `"undefined method '<<' for nil"` / `"ab"` in both;
- the emission manifest delta is exactly the two programs;
- `scripts/crystal_corpus.sh` over the two: 2 PASS;
- `scripts/crystal_agent_gate.sh`: green (agree=118 refuse=17 diverge=0).

HEAD: PASS 2,052 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED 6,966,
manifest 2,193 emitted / 9,159.
