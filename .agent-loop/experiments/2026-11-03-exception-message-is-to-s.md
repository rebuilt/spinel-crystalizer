# 2026-11-03 — Ruby's `Exception#message` IS `#to_s` (2 DIFF→PASS)

## Item

`test_exception_nonstring_message` differed on four lines:

```ruby
class TS < StandardError
  def to_s; :sym; end
end
p(TS.new.message)                  # CRuby :sym, emitted "TS"
p(raise TS rescue $!.message)      # :sym vs "TS"
class TI < StandardError
  def to_s; 42; end
end
p(raise TI rescue $!.message)      # 42 vs "TI"
```

Ruby's `rb_exc_message` calls `to_s`, so a class that overrides `to_s` answers
`message` with that SAME value — a Symbol or an Integer included. Crystal's
`message` is the internal field, so the emitted program answered the raise-time
string.

## Why the call-site route was not enough

Routing the `.message` READ to `.to_s` at the call site was tried first: the
existing arm's global gate (`!cr_any_method_named(g, "message")`) is off whenever
ANY class defines `message` (this program's `TM` does), and the receiver is typed
`TY_EXCEPTION`, so the emitter cannot tell which class answers. Measured: the
arm never fired.

## Landed

A per-CLASS spelling, emitted next to iteration 547's synthesized `to_s(io)`: an
exception class that defines `to_s` but not `message` gets

```crystal
def message
  to_s
end
```

so both answer the same value dynamically. A class that defines `message` keeps
its own; one that defines neither keeps the synthesized `to_s`/fallback.

## Measured

Manifest delta is 5 programs; all 5 were re-run through the corpus harness:

```
test_exception_nonstring_message   DIFF -> PASS
test_call_plan_renderer_result     DIFF -> PASS
test_exception_interpolated_user_to_s  PASS (held, iteration 547)
test_exception_own_to_s                PASS (held, iteration 518's canary)
test_exception_uncaught_own_to_s       PASS (held)
```

Both inventory rows are owed to the next adoption.
