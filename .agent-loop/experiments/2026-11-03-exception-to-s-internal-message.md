# 2026-11-03 — exception `to_s` reads the INTERNAL message (1 DIFF→PASS)

## Item

`test_exception_interpolated_user_to_s` differed on one line:

```ruby
class G < StandardError
  def message; "msg"; end
end
begin; raise G; rescue => g; puts "[#{g}]"; end   # CRuby [G], emitted [msg]
```

A class that overrides only `message` keeps Ruby's DEFAULT `to_s`, and
`Exception#to_s` reads the exception's INTERNAL message (nil here → the
receiver's class name). Crystal's `Exception#to_s(io)` dispatches to the
overridable `message`, so the emitted interpolation printed "msg".

## Landed

A user exception class whose EMITTED superclass is the builtin exception base
(`cr_emitted_parent < 0 && cr_exception_superclass != NULL`) and that has no
`to_s` of its own now gets a synthesized method:

```crystal
def to_s(io : IO) : Nil
  m = @message
  io << (m.nil? ? sp_ruby_class_name(self) : m)
end
```

`@message` is the inherited Crystal field (set by the emitted `super(msg)` /
the message constructor), so a user `#message` override no longer changes the
rendering, and the fallback is the RECEIVER's name (`sp_ruby_class_name(self)`,
already emitted in every program), which keeps subclasses correct — a subclass
emits no synthetic `to_s` of its own (its parent is a user class) and inherits
this one. `nil?` (not `empty?`) is the fallback test, matching Ruby's explicit
`""` message.

## Measured

Manifest delta is 39 programs (every emitted user exception class without its
own `to_s`). All 39 were re-run through the corpus harness against the adopted
baseline: exactly ONE transition, `test_exception_interpolated_user_to_s`
**DIFF→PASS** (byte-identical to CRuby), and **0 regressions** — the other 38
keep their verdicts. Its inventory row is owed to the next adoption.

## Residual

`Exception#message` itself still goes through iteration 514/518's fallback
(gated on the program defining no `message` anywhere), and `#inspect` keeps
Crystal's rendering; neither is needed by a measured program here.
