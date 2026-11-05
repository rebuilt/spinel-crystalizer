# Ruby's Object#<=> fallback for user-object operands (landed, +1 PASS)

Date: 2026-11-05 (iteration 698).

## Frontier item

M3 BUILDFAIL singleton from the `20261105-035440` survey:
`undefined method '<=>' for C` at `test_object_spaceship_default` (`o <=> o`,
`o <=> C.new`, `o <=> D.new`). The emitter's `<=>` matrix deliberately kept an
object-kind pair on the native call ("an object kind has Ruby's Object#<=> … not
statically nil"), but Crystal's Object has no `<=>` at all, so the program could
not build.

## CRuby probe (the oracle)

```ruby
class C; def ==(o) = true; end
a = C.new; b = C.new
p(a <=> a)   # 0
p(a <=> b)   # 0  (Object#<=> is `self == other ? 0 : nil`)
p(a.equal?(b)) # false
```
and `true <=> true` → 0, `true <=> false` → nil (the same Object#<=> rule).

## Implemented

`cr_emit_binop_call`, after the nilable-receiver refusal and only when the
receiver's class defines no `<=>` of its own: for a pair of user objects,
emit `(recv == arg ? 0 : nil)` when the classes match or either side defines
`==`, and the static `nil` when the classes differ and neither defines `==`
(Ruby's Object#== is identity there). Object arm only; the Bool key case in
`test_sort_by_bool_key` is a DIFFERENT seam (Crystal's own stdlib `sort_by!`
needs a Comparable key), so its emission is untouched.

## Result

`test_object_spaceship_default` BUILDFAIL→**PASS**, byte-identical to CRuby
(`diff -u ref.out got.out` empty, both exit 0). Manifest delta: exactly ONE
program. No new DIFF. Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.

Emitted main:

```crystal
p((o == o ? 0 : nil))
p((o == C.new() ? 0 : nil))
p(nil)
```
