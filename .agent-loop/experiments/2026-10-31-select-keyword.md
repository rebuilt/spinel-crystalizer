# A bare `select()` and the class-value receiver (iteration 343)

## Probes

### A bare `select()` is Crystal's channel keyword

`test_inherited_cmethod_self_call_override` emitted `p([self.to_s(), select(),
pick()])` and Crystal failed to parse `select()` ("unexpected token: \"(\"
(expecting when, else or end)") — `select ... when ... end` is a statement
keyword. Emitting `self.select()` instead parses (probed in a class method and
at top level) and the arm changes exactly ONE program's emission.

It does not make that program build: the next line is `AddTest.select()` on a
CLASS VALUE, which Crystal cannot call at all ("undefined method 'select' for
AddTest.class") — class-object dispatch is the parked rung. With one changed
program, still BUILDFAIL, and no other program affected, the fix has no metric
movement, so it is not landed on its own (it belongs with the class-value
rung).

### The Struct surface

`Struct#values_at` with a Float offset, a Range or an out-of-range Integer
(`test_struct_values_at_float_offset`) needs Ruby's truncation rule, the Range
expansion and the exact `IndexError: index N outside of array bounds: -3...3`
text — a rung of its own, not a tail fix. The existing arm covers only the
zero-argument and Symbol/String forms.

## Result

No source change. Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 323,
REFUSED 6,305.
