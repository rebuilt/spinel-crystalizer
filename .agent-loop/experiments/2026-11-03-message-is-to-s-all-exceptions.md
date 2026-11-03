# 2026-11-03 — `message` on an override-less exception answers `to_s` (latent divergence closed, no corpus move)

## Item

Iteration 559's residual: `Exception#message` IS `#to_s`, so a class with **no**
`message` override answers `to_s` — the program's own, or the message/class-name
fallback. Iteration 559 only covered a class that overrides `to_s`; a class with
neither override kept Crystal's internal field, which is **nil** for a bare
`raise A` while Ruby answers the class name.

## Measured first

```ruby
class A < StandardError; end
class B < StandardError; def message; "m"; end end
begin; raise A; rescue => e; p e.message; end   # CRuby "A"
begin; raise A, "x"; rescue => e; p e.message; end  # "x"
p B.new.message                                  # "m"
```

Before this change the emitted program answered `nil`, `"x"`, `"m"`.

## Landed

The per-class rule from iteration 559 is widened: ANY user exception class that
does not define `message` emits

```crystal
def message
  to_s
end
```

`to_s` is exactly Ruby's answer there — the user's override where there is one,
and otherwise the synthesized `to_s(io)` from iteration 547 (internal message,
or the receiver's class name on nil). A class that defines `message` keeps its
own.

## Measured

Manifest delta is 34 programs; all 34 were re-run through the corpus harness
against the adopted baseline: **ZERO transitions** (no PASS lost, no new DIFF, no
gain). The probe above is byte-identical to CRuby. A latent divergence closed
with no corpus move, like iterations 513/522/527/558.
