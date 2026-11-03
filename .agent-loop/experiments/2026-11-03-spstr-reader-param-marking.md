# 2026-11-03 — a reader of a mutable-string ivar marks a String parameter (1 REFUSED→PASS)

## Where it came from

Iteration 539's `setbyte` rung exposed `test_self_new_pins_its_own_class` as
`expected argument #1 to 'Ctx.new' to be String, not (SpStr | String)`:

```ruby
h = Holder.new(+"AAAA")      # Holder#initialize(buf : String | SpStr)
ctx = Ctx.new(h.buf, 1, 2)   # Ctx#initialize(buf : String)  <-- mismatch
w.poke(0, 66)                # Writer mutates h.buf through b = @h.buf
p ctx.peek(0)                # must print 66: Ctx kept the LIVE handle
```

A copy at the call site would be wrong (Ruby stores the handle, so the later
mutation is visible). The parameter must therefore be emitted
`String | SpStr`.

## Why the marking missed it

`cr_scan_spstr_params` marks a parameter when a call site hands it an SpStr
(`cr_scan_is_spstr`). That predicate knew `+@`, `dup`, `+`, `String.new` and a
zero-argument call whose scope is in `spstr_returns`, but NOT a reader of a
mutable-string ivar (`h.buf`). The emission-time twin
(`cr_call_returns_spstr_ivar`) could not be reused directly: it reads
`spstr_ivars`, which the scan fills AFTER its call-site walk.

## Landed

A scan-time pair, added without reordering the scan:

- `cr_scan_ivar_written_spstr` walks the ivar's own `NK_InstanceVariableWriteNode`
  nodes in the receiver's class chain and asks `cr_scan_is_spstr` on the written
  value, so the forwarding constructor `@buf = buf` is answered from the order
  the call-site walk already has (Holder's `+"AAAA"` site is scanned before
  Ctx's `h.buf` site);
- `cr_scan_call_returns_spstr_ivar` accepts a zero-argument reader
  (`class readers[]`) or a hand-written single-ivar body whose ivar passes the
  check above.

Measured: `Ctx#initialize(buf : String | SpStr)` and `@buf : String | SpStr`;
the program BUILDS and its stdout/exit status are byte-identical to CRuby
(`diff` empty), so the shared identity really survived. Manifest delta is
exactly ONE program (this one), and four co-checked `SpStr` programs keep their
statuses (`reader_read_only_no_copy` PASS, `setbyte_handle_in_place` PASS,
`ivar_recv_string_handle` REFUSED, `shared_handle_arg_keeps_object` REFUSED).

## Residual

Ordering is still load-bearing for a forwarding chain scanned in the opposite
source order (a constructor whose SpStr argument appears before the site that
gives it a handle). Making the call-site walk a real fixpoint is the durable
fix; it is not needed by any measured program yet, so it stays undone.
