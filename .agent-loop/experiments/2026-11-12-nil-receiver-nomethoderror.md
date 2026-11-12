# The raise side, slice 1: a nilable receiver raises Ruby's NoMethodError (iteration 937)

## Hypothesis

Every nilable receiver use in `cr_emit_recv` was emitted as `<recv>.not_nil!`,
so a nil receiver raised Crystal's `NilAssertionError` (`Nil assertion failed`)
where CRuby raises `NoMethodError: undefined method '<name>' for nil`. 18 of
iteration 936's 37 DIFFs in the 199-program exception prototype were this shape
(`@rows.each { }` on a nil `@rows`). Emitting the raise from a gated helper that
names the enclosing call's method should make `e.class` and `e.message` agree
with CRuby.

## Probe

`/tmp/exp/nr/prog.rb`:

```ruby
class L
  def names = @names.each { |x| puts x }
  def set_names = @names = ["a"]
end
l = L.new
begin
  l.names
rescue => e
  puts e.class
  puts e.message
end
l.set_names
l.names
```

At HEAD the emitted receiver read was `@names.not_nil!.tap { |__cr_ret0|
__cr_ret0.each() { … } }` and the run printed `NilAssertionError` /
`Nil assertion failed`. CRuby prints `NoMethodError` /
`undefined method 'each' for nil`.

A hand-patched helper was probed against Crystal 1.21:

```crystal
class NoMethodError < Exception
end
def sp_nil_recv(v, name : String)
  raise NoMethodError.new("undefined method '#{name}' for nil") if v.nil?
  v.not_nil!
end
```

An earlier two-overload spelling (`v : Nil` + `v : T forall T`) does NOT
narrow: a union static type binds `T` to the union, so the tap body still saw
`Nil`. The untyped-parameter form with an internal `nil?` test infers the
non-nil type per instantiation and compiles for every receiver shape probed.
The hand-patched program printed CRuby's two lines byte-identically.

## Emitter change

- `CrGen.recv_call_name` carries the enclosing call's name; `cr_emit_call` is
  now a wrapper that saves/sets/restores it around `cr_emit_call_inner`.
- `cr_emit_recv` computes its nilability fact BEFORE emitting the receiver, and
  when the fact fires with a name available emits
  `sp_nil_recv(<recv>, "<name>")` instead of `<recv>.not_nil!`.
- `uses_nil_recv` appends the gated helper; `uses_no_method_error` appends the
  existing gated `class NoMethodError < Exception`. (The class, not
  SpNamedError: `e.class` then needs no `sp_exc_name`, and the codebase already
  raises this class from several gated arms, e.g. the `chunk_while` nil arm.)

The superclass is deliberately `Exception` (what the existing gated class is):
when the rescue rung later declares `class NoMethodError < NameError` the two
declarations must be reconciled, or Crystal reports a superclass mismatch.

## Measurement

Two gate widths were measured over every program whose emitted `.cr` changed
(manifest diff), each re-run through `scripts/crystal_corpus.sh`:

| variant | changed programs | baseline mix | result |
|---|---|---|---|
| nilable ivar/local READ only | 122 | 106 PASS, 16 BUILDFAIL | 107 PASS / 15 BUILDFAIL |
| every named receiver use | 170 | 148 PASS, 22 BUILDFAIL | 149 PASS / 21 BUILDFAIL |

In both, the only status change was `test_str_match_position`
BUILDFAIL→PASS — a stale baseline row (iteration 929 landed after the last
adoption), not this change. **0 PASS regressions, 0 new DIFF.** The wider form
was landed: it also covers a maybe-nil CALL receiver, which the rescue rung
needs.

The 18 target programs are still REFUSED at HEAD (`rescue NoMethodError` names a
class the emitter refuses), so this slice buys no PASSes yet — it is the
prerequisite the exception rung's ordering note requires.

## Conclusion

Landed. `scripts/crystal_agent_gate.sh` green; manifest delta exactly the 170
programs re-run. Next: apply the same named raise where a nilable VALUE is used
as an operand (the `.not_nil!` in `cr_emit_operand_nn`), then re-measure the
199-program rescue prototype.
