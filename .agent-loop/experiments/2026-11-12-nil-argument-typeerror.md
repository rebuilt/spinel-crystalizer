# Iteration 939 — the raise side, slice 3: a nilable arithmetic-operand ARGUMENT raises Ruby's TypeError

## Hypothesis

Iterations 937–938 made a nilable RECEIVER raise Ruby's
`NoMethodError: undefined method '<op>' for nil` through the gated
`sp_nil_recv`. The ARGUMENT position still ended in `.not_nil!`, so
`1 + x` on a nilable `x` raised Crystal's `NilAssertionError` where CRuby
raises `TypeError` naming the coerced operand.

## Probes (CRuby 4.0.9, `/tmp/exp/nilarg/`)

The text depends on the RECEIVER's kind and, for a Float, on the operator:

| shape | CRuby 4.0.9 |
|---|---|
| `1 + x`, `1 - x`, `1 * x`, `1 / x`, `1 % x`, `1 ** x`, `1 & x`, `1 \| x`, `1 ^ x` | TypeError `nil can't be coerced into Integer` |
| `1.5 + x`, `1.5 - x`, `1.5 * x`, `1.5 / x`, `1.5 % x`, `1.5 ** x` | TypeError `nil can't be coerced into Float` |
| `1.5 & x`, `1.5 \| x`, `1.5 ^ x` | NoMethodError `undefined method '&' for an instance of Float` |
| `"a" + x` | TypeError `no implicit conversion of nil into String` (already spelled by `sp_str_plus`, 0.9x) |
| `"a" * x` | TypeError `no implicit conversion from nil to integer` |
| `[1] + x`, `[1] - x`, `[1] & x`, `[1] \| x` | TypeError `no implicit conversion of nil into Array` |
| `[1] * x` | TypeError `no implicit conversion from nil to integer` |
| `:a + x` | NoMethodError (a Symbol receiver method-misses) |

Before: `puts(1_i64 + x.not_nil!)` -> `NilAssertionError / Nil assertion failed`.
After: `puts(1_i64 + sp_nil_arg(x, "nil can't be coerced into Integer"))`.

## Change

`cr_emit_operand_nn_cmp`'s assert predicate is extracted as
`cr_operand_nilable` (same rules), and the new `cr_emit_operand_nn_arg` claims
the ARGUMENT position for a receiver kind whose text is statically known:
`TY_INT`/`TY_BIGINT` with the arithmetic operators and `TY_FLOAT` without
`& | ^`. The emitted gated helper is

```crystal
def sp_nil_arg(v, text : String)
  raise TypeError.new(text) if v.nil?
  v.not_nil!
end
```

(untyped parameter, so Crystal monomorphizes and `not_nil!` narrows; `class
TypeError < Exception` is emitted under `uses_nil_arg`; a program that also
uses the 932 coercion fold emits the class twice, which Crystal accepts as a
same-superclass reopen — verified in `/tmp/exp/nilarg/p5.cr`).

Call sites: `cr_emit_binop_call`'s argument branch (with the receiver's
`comp_ntype`), the nilable-Int ivar compound path, and both local compound
paths (the operator, the local's own type). Compound probes matched CRuby:
`n += x` -> `nil can't be coerced into Integer`; `f *= y` ->
`nil can't be coerced into Float` (`/tmp/exp/nilarg/p4.rb`, byte-identical).

## Measurement

Manifest delta is exactly 21 programs. All 21 re-ran through
`scripts/crystal_corpus.sh`: 15 PASS / 3 DIFF / 1 EXITDIFF / 2 BUILDFAIL,
every row identical to `test/crystal_corpus_baseline.txt` -- **0 PASS
regressions, 0 new DIFF**. Gate green (inventory 54 rows, ledger
agree=109/refuse=18/diverge=2). No corpus program prints the new message
(`rescue TypeError` is still refused), so the counts do not move:
PASS 1,867 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 125 / REFUSED 7,136.

## Residual (measured, no corpus program)

* An Array receiver needs the OPERATOR-level spelling: the helper narrows the
  operand to its non-nil member (`Int64`), and Crystal's `Array(Int64)#+`
  rejects it, so `[1] + x` still fails to build (it did before too; the
  narrowing cannot help). It needs `sp_arr_plus_nil(a, v, text)` at the binop
  level. A String receiver's `+` is already Ruby-faithful through
  `sp_str_plus`; `"a" * nil` and `[1] * nil` keep the assert.
* `@v += z` on a CONCRETE non-nilable ivar (`test/...` shape p3) emits the
  native compound form with no assert at all, so a nilable `z` is a build
  error (`expected argument #1 to 'Int64#+'`). The `cr_emit_operand_nn_arg`
  change does not reach it (that arm calls `cr_emit_expr` directly).
