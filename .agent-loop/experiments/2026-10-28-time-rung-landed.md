# 2026-10-28 — the Time rung: `Time.at` sub-second forms *and* the field/rounding surface (+4 PASS)

Iteration 191 measured that translating `Time.at` alone is net-negative: the
programs then stop on the Time **method surface**. This time both halves landed
together.

## `Time.at`

| Ruby | emitted |
|---|---|
| `Time.at(sec)` | `Time.unix(sec).to_local` (unchanged) |
| `Time.at(1_600_000_000.5)` | whole nanoseconds parsed from the literal's own decimal text: `Time.unix_ns(1600000000500000000_i64).to_local` |
| `Time.at(f)` for a Float expression | `Time.unix_ns((f * 1000000000.0).to_i64).to_local` |
| `Time.at(sec, usec)` | `Time.unix_ns((sec).to_i64 * 1000000000_i64 + (usec).to_i64 * 1000_i64).to_local` |
| `Time.at(0, in: …)` | still refused (a keyword hash in a positional position) |

Two build facts: the literal-text parse is required (`1234567890.123456789`
cannot round-trip through a Float64), and the `.to_i64` casts in the two-argument
form are required — an Int32 operand times an Int64 literal stays **Int32** in
Crystal and overflows (`Time.at(s.size, 5)` raised `Arithmetic overflow`).

## The surface

`nsec` → `t.nanosecond`, `usec` → `t.nanosecond // 1000`, `sec` →
`t.second`, `to_f` → `t.to_unix.to_f + t.nanosecond / 1e9`, and
`round`/`floor`/`ceil` (with or without an argument) through
`sp_time_round(t, n, mode)`, which works in whole nanoseconds
(`t.to_unix * 1e9 + t.nanosecond`, floor-divide, add the unit for ceil and for
round's half-away-from-zero rule) and rebuilds with `Time.unix_ns(v).in(t.location)`.
`sp_cmp_any` also gained a `Time` arm so the sort_by lowering orders instants.

## Result

The 11 sole-obstacle `Time.at` programs: **4 PASS / 5 BUILDFAIL / 2 REFUSED,
0 DIFF** — `issue_2865`, `issue_3089`, `sort_by_time_key`,
`time_round_floor_ceil` (all were REFUSED). The five BUILDFAILs are the next
surface (`subsec`, `eql?` on a boxed Time, and `Time.at` reached through a
constant) and the two refusals are the keyword-offset forms.

Regression checks: the 13 baselined-PASS programs that mention `Time` all still
PASS, and the 7 baselined-PASS programs whose manifest entry changed (the
`sp_cmp_any` helper gained the Time arm, which changes text for every user of the
comparator) all still PASS.

The refusal canary in `scripts/crystal_reject_test.sh` asserted
`p Time.at(1.5)` must be refused — now that it translates, the canary uses the
shape that still has no Crystal form (`Time.at(0, in: "+09:00")`, refused as a
keyword hash in a positional position). That is a capability update, not a
weakening: the canary still checks a refused Time constructor.

Expected adopted-relative counts: **PASS 1,046**, DIFF 71, BUILDFAIL 317,
REFUSED 6,503.
