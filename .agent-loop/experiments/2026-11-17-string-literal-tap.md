# 2026-11-17 (iteration 16): `"lit".tap { |x| … }` -- a String literal receiver

## Item

Item A (the immutable-String mutator model) names five remaining array-element
carriers, each of which needs a CARRIER decision. Four of them
(`route_object_ivar`, `dispatched_yield_element`, `route_dispatch_instance_exec`,
`array_concat_capture_identity`) are the parked boxed-container / mixed-literal
carrier: measured again this turn, all four emit `labels = [<SpValue box>,
<SpStr>]`-shaped declarations, so nothing small moves them.

`test/string_handle_iter_elements` is the fifth, and its refusal is on a
DIFFERENT shape than the other four: the receiver is a String LITERAL, not a
container element.

## Measurement 1: what the program needs

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/string_handle_iter_elements.rb -S
spinel-crystal-why: method '<<' is not available on this receiver (...)
unsupported=1
```

The program is

```ruby
a = [+"a"]
a.each { |x| x << "!" }        # already works: Array(SpStr) element (iteration 14)
p a
begin
  "t".tap { |x| x << "!" }
rescue FrozenError
  puts "FrozenError"
end
```

CRuby (no `--enable-frozen-string-literal`) answers `["a!"]`: the literal `"t"`
is a FRESH MUTABLE String, `tap` hands it to the block, `<<` mutates it, and
the result is discarded.

## Measurement 2: hand-patched emitted `.cr`

Emitted with the `tap` line replaced by a plain assignment (so the file emits),
then the line hand-written as the shape a rung would produce:

```crystal
begin
  SpStr.wrap("t").tap() do |x|
    sp_mut_shovel(x, "!")
  end
rescue _sp_ex24 : FrozenError
  puts("FrozenError")
end
```

`crystal build --release` accepts it and the program prints `["a!"]`, identical
to CRuby. So the whole program needs exactly two things: the literal receiver
wrapped in the mutable buffer, and the block parameter recognised as that
handle.

## Conclusion / the landed rule

A String LITERAL evaluated in a receiver position cannot be aliased (each
evaluation makes a fresh object), so emitting it through `SpStr.wrap(…)` is a
faithful model of Ruby's fresh mutable literal, and `tap` then answers that same
value. `cr_emit_call_inner` claims `"lit".tap { |p| … }` (one required
parameter, no other shape) and emits

```crystal
SpStr.wrap(<lit>).tap() do |p| … end
```

marking `p` in `spstr_locals` so the existing SpStr arms (`cr_spstr_mutator_recv`
-> `s << x`, `cr_missing_method`'s SpStr escape) see the handle. The name mark
is gated on `cr_local_name_never_written` because those sets are NAME-keyed.

Trap recorded: marking `spstr_maybe` instead of `spstr_locals` does NOT work --
the `TY_STRING`/`<<` row of `cr_missing_method`'s receiver table is consulted
before any emission arm, and only `cr_read_is_spstr` (the definite set) has the
escape hatch at that point.

## Result

Manifest delta is EXACTLY `test_string_handle_iter_elements`
(`crystal_emission_manifest.sh check` names it as the single NEW-EMIT row), so
no other corpus program emits a `"lit".tap` shape. The one-program corpus run is
1 PASS, byte-identical to CRuby. The other four Item A programs are unchanged
and stay REFUSED (they are the boxed-container carrier).
