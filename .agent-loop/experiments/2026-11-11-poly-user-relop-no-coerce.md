# Ordered comparison on a poly/union value (`test/poly_user_relop_no_coerce`)

## Hypothesis

The program's `<`/`>`/`<=`/`>=` on a mixed-literal element
(`vals = [Money.new(1), 3, Euro.new(5), 2.5]`) is a compile error because
Crystal cannot resolve an ordered operator through the element union
`Float64 | Int64 | Money`. The arithmetic operators got a per-kind runtime
dispatch (`sp_add_any`/`sp_sub_any`/`sp_mul_any`); ordering needs the same,
plus two seams the build exposes:

1. `lt(a, b) = a < b` on union parameters is emitted as `sp_box(a) < sp_box(b)`,
   whose `sp_scalar_cmp` raises for a user object (Money defines `<`, not `<=>`).
2. `vals.select { |v| v.is_a?(Money) }` keeps the element union, so the sort
   block's `a > b` and `map(&:c)` still see the union.

## Measurements

- `bin/spinel --target crystal test/poly_user_relop_no_coerce.rb -S` then
  `crystal build`: `Float64#<` cannot take `(Float64 | Int64 | Money)`.
- Hand patch of the emitted `.cr` (recorded below) with:
  * `sp_rel_any(x, y, op)` — `case x` on Int/Float/String/Symbol plus a
    `when Money` arm, the operand narrowed with `y.is_a?(Money)` (a bare
    `x < y` on the union fails to compile, measured: `undefined method 'c' for
    Float64 (compile-time type is (Float64 | Int64 | Money))`);
  * the `select` result narrowed with `.map { |__spn| __spn.as(Money) }`
    (`as(Array(Money))` is rejected: "can't cast Array(Float64 | Int64 | Money)
    to Array(Money)").
  Result: **byte-identical** to `test/poly_user_relop_no_coerce.rb.expected`.
- CRuby 4.0.9 message probe: `1 < M.new(1)` → `ArgumentError: comparison of
  Integer with M failed`; `true < 1` → `NoMethodError: undefined method '<'
  for true`; `nil < 1` → `... for nil`. The helper's fallbacks spell those.

## Conclusion

Landed as:
- an emitter arm in `cr_emit_binop_call` routing ordered comparisons of a
  poly/union value (TY_POLY, a union parameter, an emitted union, or a
  mixed-literal element read) through `sp_rel_any`;
- the gated runtime helper with per-program-class arms (only the operators the
  class defines, the operand narrowed to the receiver class, the class's own
  parameter type checked to accept it);
- `cr_select_narrow_class`: a `select`/`filter`/`find_all` whose block VALUE is
  exactly `param.is_a?(C)`/`kind_of?`/`instance_of?` on a program class over a
  mixed array literal narrows its result with a checked element cast.

`test/poly_user_relop_no_coerce` BUILDFAIL→PASS (byte-identical).
