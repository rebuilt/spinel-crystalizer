# 2026-10-27 — Kernel#Integer / Kernel#Float, and Ruby's `to_i(base)` prefix table

Item: the largest coherent refusal family in the sole-obstacle survey that a
runtime helper could close: `method 'Integer' is not in the Crystal subset`.

## Why this family

Rebuilt the frontier from the repo's own tools (the state's "next item" was the
boxed-`[]` runtime rung, whose emitter pieces had all been reverted and whose
last measurement showed it needs a container fallback):

- `awk -F'\t' '$3=="fixable"' test/crystal_diff_inventory.tsv` → 0 (M2 closed).
- `scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261027-184129 2` →
  304 BUILDFAILs, largest first-error cluster 3, 260 singletons.
- `scripts/crystal_obstacle_survey.sh` → 537 sole-obstacle programs on
  `method 'X' is not in the Crystal subset`; a per-name breakdown of the
  per-program `SPINEL_CRYSTAL_WHYS=1` scans (all 6,589 refusals, 30 s) gave
  `method` 36, `Rational` 29, `proc` 27, `class` 21, **`Integer` 16**,
  `Complex` 15, `pack` 9, … The proc/lambda, `method`, `class`, Rational and
  Regexp families all need a new representation (Proc, Method object, class
  object, Rational/Complex value model, a `Regexp` class object); `Integer` is a
  self-contained conversion helper.

## Hypothesis

`Integer(x[, base])` and `Float(x)` are strict, base-aware conversions; Crystal
has only the lenient `String#to_i`/`#to_f`, no base prefixes and no base
argument. A runtime helper that reproduces CRuby's answers *and messages* should
turn the family into PASSes without touching any emitted program that does not
call them.

## Experiment (pure Crystal, before touching the emitter)

Prototyped the helper in `/tmp/opencode/exp/intconv/` and diffed ~70 calls
against the CRuby oracle (`ruby -e ...`). Ruby's rules measured:

- prefixes with base 0/nil: `0x`/`0b`/`0o`/`0d`, and a bare leading `0` means
  octal *as a digit* (`0_7` is 7, `0_8` is invalid); with an explicit base only
  a *matching* prefix is skipped (`"0d19",16` is 3353, `"0x1f",10` invalid);
  underscores only between digits.
- `Integer(nil)`/`Integer(:s)`/`Integer(true)`/`Integer([])` → TypeError with
  Ruby's `can't convert <nil|true|Class> into Integer`; a base with ANY
  non-String value → ArgumentError `base specified for non string value`
  (including nil, `Integer(5,0)` is 5 because 0 means "no base"); a Float
  truncates and a non-finite Float raises FloatDomainError; a String with an
  embedded NUL is invalid.
- `Float(s)` rejects `inf`/`nan` spellings (Crystal's `to_f64` accepts them),
  accepts hex floats and digit separators, and saturates to ±Infinity/±0.0
  instead of raising on exponent overflow.
- `String#to_i(base)` is the LENIENT variant of the same table (`"12abc"` → 12,
  `""` → 0) and also accepts a matching prefix (`"0d19".to_i(10)` is 19,
  `"017".to_i(0)` is 15) — Crystal's `prefix:` option ignores the requested base
  (`"017".to_i(16)` came back 17 where Ruby answers 23).

All ~70 prototyped cases matched CRuby.

## Emitter + measurement

Three arms plus one shared parser in the conditionally emitted runtime block:

1. `Integer`/`Float` (bare or on `Kernel`) with no keyword arguments and a
   non-user-object argument → `sp_int_conv` / `sp_float_conv`.
2. `String#to_i(base)` (the plain form too) → `sp_to_i_arg`, so the prefix table
   is shared; the poly receiver's `sp_to_i_base` delegates to it.
3. `String#/SpStr#to_f` and poly `to_f` → `sp_to_f_arg` / `sp_to_f_any`
   (`String#to_f` is lenient in Ruby and strict in Crystal; SpStr has none).
4. `nil.to_i`/`nil.to_f` → `0_i64`/`0.0` (Ruby's NilClass; Crystal's Nil has
   neither, and the family's strictness test prints them).
5. Empty `else` → an explicit `nil`: Ruby's `begin ... else ... end` answers the
   else value and an empty else is nil, while Crystal keeps the body's value.
   Exposed by `test_begin_else_value`, which the refusal had masked.

Measured on the manifest-diff subset (29 programs — the manifest is a full hash
of every emitted program, so byte-identical programs cannot change):

```
16 REFUSED -> PASS      0 PASS regressions      0 new DIFF
 2 REFUSED -> BUILDFAIL (follow-ups, below)
```

Gains: `begin_else_value`, `block_tail_rescue_modifier`, `endless_method_rescue`,
`integer_0d_prefix`, `integer_argument_error`, `issue_3299_integer_base_poly`,
`kernel_float_integer_strict`, `kernel_float_strict`,
`kernel_integer_float_errors`, `kernel_integer_float_strict_nil`,
`kernel_integer_with_base`, `range_held_rescue_mod`, `rescue_modifier_assign`,
`rescue_return_with_ensure`, `shared_string_read_back_conversions`,
`yield_self_method_return`. The 10 baselined PASSes whose emitted text moved
(`string_to_i_base`, `string_to_i_base_zero`, `string_to_i_signed_minimum`,
`poly_to_i_base`, …) stayed PASS.

## Follow-ups (recorded in BLOCKERS.md)

- `test_poly_count_nilable_user_count`: `@count = qty.nil? ? nil : Integer(qty)`
  — the ternary is `Int64 | Nil` and the ivar is declared `Int64`; needs the
  nilable-ivar rule, not this rung.
- `test_rescue_value_empty_container`: `b = ([] rescue 0)` types the empty array
  `Array(SpValue)` and `b << 1` is not boxed at the store; needs the boxed array
  store rung.

## Conclusion

Landed. Expected adopted-relative counts: PASS 985, DIFF 71, BUILDFAIL 306,
REFUSED 6,571 (16 gains, 2 new build failures recorded). Not re-baselined: that
needs a loop-owned full corpus run.
