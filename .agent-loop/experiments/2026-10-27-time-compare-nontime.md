# 2026-10-27 — a Time compared with a non-Time object

Item: `test_time_compare_nontime` (BUILDFAIL, `expected argument #1 to
'Time#<=>' to be Time, not Int64`).

## Measurement (CRuby 4.0.6)

```
t == 5     # false      t != 5   # true      t <=> 5  # nil
t == "x"   # false      a <=> "z" # nil       a < 5    # ArgumentError
a < b      # true       a <=> b  # -1         a == a   # true
```

Crystal's `Time#<=>` takes only a Time, so every one of these fails to compile.

## Change

A TY_TIME receiver compared with an operand that is statically NEITHER a Time
NOR poly/unknown emits `sp_time_eq_other` (== / `!` for !=), `sp_time_cmp_nil`
(<=>) or `sp_time_cmp_fail` (ArgumentError, "comparison of Time with
<operand.inspect> failed") for the ordering operators. The poly/unknown
exclusion matters: `test_time_cmp_nilable_operand` compares against a
`Time | nil` local, which is a Time at run time — the first cut caught it and
turned that program's named REFUSED into a BUILDFAIL, so the gate now leaves
unknown operands to the existing refusal.

## Result

- `test_time_compare_nontime`: BUILDFAIL → PASS (all nine lines).
- `test_time_cmp_nilable_operand` stays REFUSED (its `Time.now + timeout`
  seam is untouched).
- Manifest changed for exactly `test_time_compare_nontime`. Gate green.
