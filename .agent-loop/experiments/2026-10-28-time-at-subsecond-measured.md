# 2026-10-28 — `Time.at` sub-second forms: translation works, no program gets through

## What was built (then reverted)

The refusal said "Crystal's Time.unix takes one Int; Time.at with a fractional or
sub-second argument has no Crystal form". Crystal's `Time.unix_ns` does take
nanoseconds, so the forms translate:

| Ruby | emitted |
|---|---|
| `Time.at(sec)` | `Time.unix(sec).to_local` (unchanged) |
| `Time.at(1_600_000_000.5)` | exact ns parsed from the literal's own decimal text: `Time.unix_ns(1600000000500000000_i64).to_local` |
| `Time.at(f)` for a Float expression | `Time.unix_ns((f * 1000000000.0).to_i64).to_local` |
| `Time.at(sec, usec)` | `Time.unix_ns(sec * 1000000000_i64 + usec * 1000_i64).to_local` |
| anything else (`in:` keyword, Rational, fractional second arg) | refused by name |

The literal-text parse matters: `Time.at(1234567890.123456789)` cannot round-trip
through a Float64, so the emitter converts the written decimal to whole
nanoseconds at compile time (`cr_at_ns_literal`). Two Crystal syntax facts were
learned by build: the suffix is `_i64`, not `LL`, and `Time.unix_ns` needs it on
every integer in the expression.

## Measurement

11 sole-obstacle `Time.at` programs:

| variant | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| forms + `Time` arm in `sp_cmp_any` | 0 | **1** | 5 | 5 |
| forms only (no `Time` cmp arm) | 0 | 2 | 4 | 5 |

The forms themselves are right — `sort_by { |s| Time.at(100 - s.size) }` orders
by instant once `sp_cmp_any` knows `Time` (its first two output lines match
CRuby). Every program then stops on the **Time method surface**, which the
refusal had been hiding:

- `test_issue_2865` — `undefined method 'to_f' for Time`
- `test_issue_3089` — `undefined method 'floor' for Time`
- `test_time_at_subsec` — `undefined method 'usec' for Time`
- `test_time_in_container` — `undefined method 'eql?' for Time`
- `test_time_round_floor_ceil` — `undefined method 'round' for Time`
- `test_sort_by_time_key` — the Time comparator works, then `Time.at(s.size, 5)`
  path dies with an Arithmetic overflow inside Crystal's fiber stack pool

So translating `Time.at` alone converts REFUSED into BUILDFAIL (five) and a DIFF
(one) for zero PASS: the unit of work is the Time *surface* (`to_f`, `usec`,
`nsec`, `subsec`, `round`, `floor`, `eql?`, `<=>`), not the constructor.

## Conclusion

Reverted (`git checkout src/codegen_crystal.c`; `bin/spinel` rebuilt). Recorded
so the next attempt starts from the surface list rather than the constructor.
Counts unchanged: PASS 1,034 adopted (1,037 expected at HEAD), DIFF 71,
BUILDFAIL 320, REFUSED 6,517.
