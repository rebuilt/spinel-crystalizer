# n176 — `Integer#pow` / `**` with a literal negative exponent (2026-12-01)

Item (from STATE `## NEXT`): three sole-obstacle programs and one exposure.

## Measured at the n175 HEAD

```
$ grep -n "pow" test/integer_pow_negative_unit.rb
p 1.pow(-1), (-1).pow(-1), (-1).pow(-2), 1 ** -3, (-1) ** -3, (-1) ** -4
...
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/integer_pow_negative_unit.rb -S
spinel-crystal-why: method 'pow' is not in the Crystal subset        (x5)
```

Crystal's `Int#**` with a negative Integer exponent compiles and then raises at
run time (`Cannot raise an integer to a negative integer power`); the emitter
spells `2 ** -2` as `2_i64 ** -2_i64` today (probe `/tmp/exp/pow/p1.rb`), so it
is a latent divergence — the four `*pow*` files refuse before reaching it.

CRuby 4.0.9 answers (probed, and `test/*.pow*.expected` agrees):

```
2 ** -2           => (1/4)          .class => Rational
1 ** -3           => 1              1.pow(-1).class => Integer
(-1) ** -3        => -1
(-1).pow(-9223372036854775807) => -1
0 ** -1           => ZeroDivisionError: divided by 0
0.pow(0)          => 1
```

So the answer `**`/`pow` gives is Integer for a base of 1 or -1, a Rational for
every other non-zero base, and a raise for a zero base. The static answer type
therefore depends on the VALUE of the base, which the emitter can only decide
when the base is a statically known Integer.

## Pieces

1. `cr_int_pow_base_lit()` — resolve a side-effect-free base to an Integer
   literal: an `IntegerNode`, parentheses, a local whose only write is one,
   a constant-index read of an array literal (inline, or a local whose only
   write is the literal with no direct mutator — the same rule
   `cr_expr_definite_nil` already uses), a `*` of two such, and
   `Integer.sqrt(lit)`.
2. `cr_emit_int_pow_neg()` — the negative-exponent arm, reached from
   `cr_emit_binop_call` for `**` and from `cr_emit_call_special` for `pow`:
   - a resolved base of 1 / -1  -> the Integer literal (`1`, or the sign of -1
     by the exponent's parity; no huge intermediate);
   - a resolved base of 0       -> `(raise DivisionByZeroError.new("divided by 0"))`
     (Crystal's class name; the `.class` shim already renders it
     `ZeroDivisionError` and the rescue-clause map spells it the same);
   - any other resolved base    -> `sp_rat_make(±1, |base|**|exp|)` when the
     denominator fits Int64, else a named refusal;
   - a definite-Integer base    -> `sp_int_pow_neg(base, exp)`, a gated runtime
     helper answering `Int64 | SpRational` (the union type is already used by
     `sp_time_subsec`), which raises Ruby's ZeroDivisionError text at a zero
     base and keeps the ±1 arms exact for any exponent size;
   - anything else (poly/union/Float/Rational base) keeps the existing refusal.
3. A non-negative literal exponent on `pow` is plain `**` (Ruby's rule): emitted
   as a parenthesised native product for a numeric receiver.
4. `.class` of a statically answered Rational is Ruby's `Rational`; the emitted
   value's Crystal class name would be `SpRational`, so the `.class` arm folds
   the statically known answer (only the Integer answers are ±1, whose runtime
   name is already `Integer`). No prelude change, so the manifest delta stays
   the four programs that carry the call.

## Diff

See the commit `crystal: n176 ...`. Files: `src/codegen_crystal.c`
(new resolver + arm + gated helper, one `.class` fold).
