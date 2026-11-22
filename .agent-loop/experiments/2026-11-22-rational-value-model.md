# 2026-11-22 — the Rational value model: one value, two emission seams

Item 1 of the handoff (`## NEXT`, n35's census). The census found 44 programs
refusing ONLY on Rational-named obstacles; this rung implements the four pieces
the census named and moves 20 of them.

## The value

`TY_RATIONAL` now maps to a CONCRETE `SpRational` (not a boxed `SpValue`), so a
Rational-typed slot, parameter and return type carry it, and an unknown name on
a Rational receiver stays a NAMED refusal instead of a build error. The gated
struct (emitted under `uses_rational`, which the value's own emission sets) grew
from the three-method Time helper into Ruby's surface:

- `self.build(n : Int128, d : Int128)` — sign normalisation onto the numerator,
  gcd reduction, Ruby's `divided by 0`, and a `RangeError` when a reduced term
  does not fit the Int64 slot. The Int128 intermediate is what keeps a cross
  product past 2**64 exact (`test_rational_reduce_wide_and_min`).
- exact Float→Rational (`sp_rat_f`, the frexp pair), the strict String parse
  (`"  -5/2 "`, `"2.5"`, Ruby's `invalid value for convert(): "x"`), and the
  Integer/Symbol/nil coercions with Ruby's own TypeError text.
- readers (`to_s` `1/2`, `inspect` `(1/2)`, `numerator`, `denominator`, `to_r`,
  `to_f`, `to_i`, `to_int`, `truncate`, `floor`, `ceil`, `round` with an
  argument, `abs`, `abs2`, `zero?`) and the Mixed-number operators
  (`+ - * / quo fdiv div == === != <=> < <= > >=`, each with SpRational, Int and
  Float arms where Ruby has them, plus a catch-all that answers Ruby's coerce
  TypeError / comparison ArgumentError).

## The two seams

1. `Kernel#Rational(...)`: the call arm builds `sp_rat_v2(a, b)` when both
   arguments are kinds the value carries, and refuses BY NAME otherwise (a
   Bignum part, a user object Ruby would `to_int`/`to_r`, a value the analyzer
   left poly, a Float literal whose exact pair needs a shift past 64 —
   `cr_rat_float_node_fits`).
2. `NK_RationalNode` (`2/3r`, `1r`): the parser carries the exact num/den, so
   the literal emits `sp_rat_make(n, d)`; a part flagged `rat_big` is refused by
   name.

The method allowlist gained `cr_rational_operator`, so a Rational receiver's own
surface reaches the value instead of dying at the allowlist.

## Measurement

`crystal_emission_manifest.sh generate` names a delta of exactly **24 programs**
(20 newly emitted, 4 re-emitted). All 24 re-ran through the corpus harness:

- **7 REFUSED→PASS** — `int_case_eq_rational`, `issue_2918`, `issue_3186`,
  `nil_to_r_rational`, `rational_ctor_exact`, `rational_reduce_wide_and_min`,
  `typed_array_include_rational_reopen_float`;
- **1 REFUSED→DIFF** — `issue_3308_mixed_fold_seed` (row OWED at the next
  adoption; family `coercion`, structural: `inject(0)` makes the accumulator an
  Integer, so `acc * Rational` reaches `sp_mul_any`, which has no Rational arm —
  the boxed/poly numeric dispatch this slice skips);
- **12 REFUSED→BUILDFAIL** exposures at each program's next seam
  (`coerce_factory_and_explicit_call`, `int_step_rational`, `issue_2934`,
  `issue_3159`, `issue_3233`, `kernel_rational_string_zerodenom`,
  `poly_rational_arithmetic`, `range_sum_empty_float_seed`,
  `rational_div_family`, `rational_step`, `rational_to_i_from_sum`,
  `typed_array_include_reopened_eq`);
- **4 held PASS** (`nil_rationalize_variable`, `nilclass_bool_ops_conversions`,
  `time_at_subsec`, `time_in_container_accessors`), 0 PASS lost.

Manifest: 2,329 emitted / 6,830 refused. HEAD expects **PASS 2,188 / DIFF 35 /
EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,830**.

## Not in this slice

`rationalize`, `Time.at(…, Rational)`, `divmod`/`modulo`/`remainder`, `hash`
precision, boxed/poly dispatch (which is what the new DIFF needs), and a
Rational `#<=>` inside a sort block — the census's skip list, unchanged.
