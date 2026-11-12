# Ruby's numeric operand coercion (landed at iteration 932)

The rung was measured at iteration 931 and carried here as the `## NEXT` item
(`experiments/2026-11-12-numeric-operand-coercion.md` records that measurement).
This turn landed it and re-verified both targets.

## Hypothesis

Two 13-line programs are BUILDFAIL only because Crystal has no overload for a
foreign operand of an arithmetic/shift operator:

- `test/float_coerce_typeerror`: `1.5 + nil` and friends must raise Ruby's
  `TypeError: <name> can't be coerced into Float`.
- `test/integer_shift_float_and_coerce`: `5 << 2.0` (truncated count, negative
  shifts the other way), `5 & 2.0` (TypeError naming the VALUE), and `5 % "x"`
  / `5 * :sym` / `5 % [1]` (TypeError naming the class).

## Commands

```sh
make -j"$(nproc)" bin/spinel
bin/spinel --target crystal test/float_coerce_typeerror.rb -S > /tmp/opencode/exp11/x.cr
crystal build --release -o /tmp/opencode/exp11/x.bin /tmp/opencode/exp11/x.cr
ruby test/float_coerce_typeerror.rb > ref; ./x.bin > got; diff -u ref got
# and the same for test/integer_shift_float_and_coerce
```

Both `diff` runs are empty (byte-identical to CRuby 4.0.9).

## Result

Four pieces, exactly as the 931 recipe described:

1. `cr_is_arith_op` + `cr_num_foreign_name` fold a statically numeric receiver's
   arithmetic with a nameable non-numeric operand to
   `raise TypeError.new("<name> can't be coerced into <Float|Integer>")`.
2. A Float operand of `&`/`|`/`^` on an Integer receiver is the same TypeError
   rendered by the operand's VALUE (`#{(2.0).inspect}`).
3. `<<`/`>>` with a Float count on an Integer receiver go through
   `sp_int_shl`/`sp_int_shr` (`k = n.to_i64; k < 0 ? x >> -k : x << k`); `>>`
   returns 0 from `cr_emit_binop_call` for this shape only (it IS a binop in the
   table, unlike the shovel `<<`).
4. `class TypeError < Exception` under `uses_num_coerce_fold`.

## Difference from the 931 recipe (measured, kept)

The fold drops both operands' emissions, so it is gated on `cr_num_pure`
(a pure read/literal, or an array literal built only from such): Ruby evaluates
both operands before the operator raises, so a printing operand must not be
swallowed. Neither corpus program is affected (all operands are literals); the
manifest delta is still exactly the two targets.

The receiver gate is `TY_INT`/`TY_FLOAT` only, and `sp_int_shl`/`sp_int_shr`
take `Int64` — a `TY_BIGINT` receiver keeps its old path (a shifted Bignum is
out of the modelled range).

## Counts

Manifest delta exactly the two programs (both re-run byte-identical, no other
corpus program emits either shape). Expected after landing: **PASS 1,864 / DIFF
33 / EXITDIFF 2 / BUILDFAIL 124 / REFUSED 7,136**.
