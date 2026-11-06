# Frontier probes that did not land (iteration 796, 2026-11-06)

## Definite-nil receiver call → `NoMethodError` (reverted)

`nil.foo` was translated to `raise(NoMethodError.new("undefined method 'foo'
for nil"))` so a `rescue` modifier (`nil.foo rescue super`) runs its arm. The
measured emitter delta was 4 programs, and it REGRESSED two PASSes and exposed
a third:

- `test_bang_op_ruby_truthy`: `!nil` is `true` in Ruby (NilClass#!); `!` was
  not in the NilClass allowlist, so the raise replaced a working answer.
- `test_safe_navigation_returns_nil`: `nil&.foo` must short-circuit to nil; the
  arm fired inside the safe-navigation lowering.
- `test_nil_rationalize_variable`: `NilClass#rationalize` is `(0/1)` — the
  parked Rational gap — so the raise turned a BUILDFAIL into a DIFF.

The shape needs the safe-navigation context and the full NilClass surface
(including Rational/Complex) before it can be honest; reverted.

## `test_ivar_lazy_init_push_via_inherited_getter` — getter-returned boxed array

The lazy-init getter `def errors; @errors = [] if @errors.nil?; @errors; end`
has `ret_obj_may_nil` set (9) while `@errors` is pinned `Array(SpValue)`. Two
pieces are missing: the may-nil CALL receiver assert in `cr_emit_recv` is
restricted to object-typed calls (widening it to every may-nil call did not
reach this push — the `<<` on the getter result is emitted by a poly-call path
that does not assert), and the push itself is not boxed (`Array(SpValue) <<
String`). Both need the getter-returned boxed-container push model.

## `test_case_nilable_int_subject` — nilable array read

The analyzer's nil fact for `fetch(i) = @code[i]` is `ret=TY_INT`,
`ret_obj_may_nil=0`: array index misses are not modelled as nilable, so the
tail read cannot be emitted `[]?` from the existing facts. It needs the
analyzer's nil model for container reads (`make test`), then the case-range
guard (measured working in iteration 783's probe) for the `when 2..8` labels.

## `test_nil_hash_param_boxed_as_nil` — missing-key nil

`@headers[key]` inside `Req#[]` must answer nil on a miss (Ruby's Hash#[]),
while the emitter asserts at the read. Making the read nilable needs the same
analyzer nil fact for a hash read; the fresh-literal cast that would fix
`box[1]["k"]` (iteration 57) only exposes this second seam.
