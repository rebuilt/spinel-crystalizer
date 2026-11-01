# `to_s` handed to a `String | SpStr` parameter keeps the handle

Date: 2026-11-01 (iteration 453). Frontier: the fixable DIFF row
`test_route_bang_to_s_arg`.

## Question

```ruby
def grow(b)
  b << "!"
  nil
end
t = +" b "
grow(t.strip!.to_s)
p t          # "b!"
```

The emitted program printed `"b"`: `grow(t.strip!.to_s())` handed the callee a
Crystal `String` (a COPY of the buffer), so the append never reached `t`.
Ruby's `String#to_s` answers the receiver itself, and the backend's mutable
String (SpStr) IS that String; the callee's parameter is already spelled
`String | SpStr` (the mutation pin), so it can take the handle.

## Measurement

Two probes settled the rule:

```
grow(t.to_s)            -> emitted grow(t)        (a bare local: correct)
grow(u.strip!.to_s)     -> emitted grow(u.strip!().to_s())   (still a copy)
```

The second is not a plain identity: Ruby's mutators answer nil when they changed
NOTHING, and `nil.to_s` is a FRESH `""` (an append to it must not touch the
receiver). Conversely a mutator that did change the string answers self, and
`to_s` of that is the same object. So the answer is a run-time choice:

```crystal
def sp_mut_to_s(v : SpStr?) : String | SpStr
  v.nil? ? "" : v
end
def sp_mut_to_s(v : String) : String; v; end
def sp_mut_to_s(v) : String; v.to_s; end
```

Both test shapes (a local handle and a mutator answer) then agree with CRuby,
and a no-op mutator would take the `""` arm.

## Implementation

- `cr_arg_is_spstr_param` (mirroring `cr_arg_is_spstr_array_param`): true when
  the node is a direct argument whose callee parameter is emitted
  `String | SpStr`.
- `cr_emit_call_special`: a zero-argument `to_s` in such an argument position is
  emitted as `sp_mut_to_s(<receiver>)` (gated by `uses_mut_to_s`). This
  replaces the narrower "definite SpStr passthrough" first cut, which did not
  catch a mutator receiver.

## Result

Manifest delta is exactly 1 program. The targeted run gives
`test_route_bang_to_s_arg` DIFF→**PASS** (byte-identical `"b!"`), with no PASS
regression and no new DIFF. Gate green (inventory unchanged -- the row stays
until the next full run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,395**, DIFF **95** (5 fixable), BUILDFAIL 320,
REFUSED 7,347.
