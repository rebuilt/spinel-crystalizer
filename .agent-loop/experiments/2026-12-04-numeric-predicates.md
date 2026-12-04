# numeric predicates: negative? / positive? / nonzero?

Date: 2026-12-04 (iteration 3 of the 2026-12-04 run, phase n254)

## Hypothesis

The three names are missing from the emitter's method allowlist, not from any
deeper model: `zero?` sits in `cr_builtin_ok` with a receiver-kind guard
(`cr_emit_call_special`), and the analyzer types the sole-obstacle targets'
receivers as a DEFINITE Integer. If so:

- `negative?`/`positive?` can pass through to Crystal for a definite
  `TY_INT`/`TY_FLOAT` receiver (Crystal spells both, and agrees with CRuby,
  including `(-0.0).negative? == false`);
- Crystal has no `nonzero?`, so Ruby's self-or-nil answer is spelled inline
  with one temp: `((tmp = recv) != 0 ? tmp : nil)`.

## Measurement (instrumented emitter, temporary SPINEL_CRYSTAL_TYDEBUG print)

| program | name | receiver type (analyzer) | user method |
|---|---|---|---|
| block_param_from_boxed_value | negative? x2 | int | no |
| int_min_local_reads | negative? | int | no |
| int_min_plain_locals | positive?, negative? | int | no |
| int_opt_p_inspect | nonzero? x4 | int | no |
| next_in_then_block | negative? | int | no |
| poly_reduce_operator_symbol | negative? | int | no |
| safe_nav_predicate | positive? (x2 int, x1 poly) | int / poly | no |

Hypothesis confirmed: every reachable target site is a definite Integer (the
one POLY site is `v&.positive?` over a method parameter called with `5` and
`nil`, which the emitted Crystal parameter types `Int64 | Nil`; safe navigation
handles the nil).

## Result after the change

`negative?`/`positive?` pass through for `TY_INT`/`TY_FLOAT`/`TY_POLY`/
`TY_UNKNOWN` (matching the `zero?` arm's widened-receiver acceptance, which is
how the analyzer's POLY block-parameter read reaches Crystal's concrete
parameter); every other kind (Bignum, String, containers, user types, nil)
refuses by name. `nonzero?` is claimed only on a definite `TY_INT`/`TY_FLOAT`
and is a named refusal elsewhere (a user object must raise in Ruby; Crystal's
`!= 0` would compile and answer wrongly).

Corpus harness over all 38 programs that mention one of the three names:

- 4 REFUSED -> PASS, byte-identical: `test_block_param_from_boxed_value`,
  `test_int_min_local_reads`, `test_int_opt_p_inspect`,
  `test_safe_nav_predicate`.
- 1 REFUSED -> DIFF: `test_int_min_plain_locals` (new inventory row,
  float-math/structural). The new predicates clear its refusal, and the program
  then stops on an UNRELATED seam: its next read is `x.to_i` on the Float
  `-9.223372036854776e+18` (= -2^63), where Crystal's `Float#to_i64` raises
  `OverflowError` and CRuby answers `-9223372036854775808` (the parked
  Int64-min/Float-conversion family). Hand-patched `.cr` confirms the predicates
  themselves are byte-identical up to that line.
- 0 status changes on the other 33 (2 baselined PASSes held, 31 REFUSEDs held).

`test_next_in_then_block` and `test_poly_reduce_operator_symbol` stay REFUSED:
their next obstacle is a compiler-synthesized `__enum_flat_map__0` /
`__enum_partition__0` helper call (the operator-symbol / flat_map lowering), a
separate rung.

Manifest delta is exactly those 5 programs (2,831 -> 2,835 emitted).

## Dead end

None. The temporary type probe was removed before the commit.
