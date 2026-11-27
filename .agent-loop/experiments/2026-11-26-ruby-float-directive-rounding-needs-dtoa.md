# 2026-11-26 — the Ruby float-directive rounding rule (n133 candidate, PARKED)

## The question

n132 refuses `printf` with a Float directive and names the reason: Crystal's
`sprintf` rounds a fixed precision on the exact binary value (`%.2f` of 2.675 →
`2.67`) where Ruby answers `2.68`, and it takes no object answering `to_f`. The
same engine serves `Kernel#format`, `#sprintf` and `printf`, so one Ruby-faithful
renderer would close `test_format_fixed_precision_rounding` and
`test_format_float_user_to_f_printf` (both REFUSED at HEAD) plus the `format`
side, `test_format_float_user_to_f`.

Before writing any code: **what rule does this CRuby (4.0.9) actually use?**
If it is "round the shortest round-trip decimal, half-to-even" (the obvious
design, and what iteration 569/570's `to_s(io)` shim already produces), the
renderer is a decimal-string rounder — a day of work. If it is something else,
it is a dtoa port.

## Method

Four grids over `format("%.Pf", v)` (P in 0..17), 118k–150k rows each, values
built from `x/100.0`, every `…5` decimal literal of 1–4 fractional digits,
`rand * 10**rand(-8..13)`, `Rational(a, 2**k)` (dyadic → exact ties),
negatives, powers of two, and 1e14-magnitude values. Probes:
`/tmp/opencode/fmt/probe{2,3,4,5,6,7}.rb`.

Candidates evaluated (all decided on digits, no float rounding hiding in them):

| # | rule | mismatches |
|---|------|-----------|
| B | exact binary value, half-to-even (= C's printf = Crystal's `sprintf`) | 831 / 126 909 |
| P2 | half-even on the DOUBLE product `v * 10.0**p` | 2 035 / 126 909 |
| P4 | same, scaled by `10.0**(p+1)` and dropping the extra digit | 2 140 / 126 909 |
| A | shortest round-trip decimal, half-to-even | 13 564 / 150 588 |
| A′ | A + "decide by the exact side when the result would be zero" | 13 531 / 150 588 |
| hybrid | A when the value round-trips in ≤ N significant digits, else B | **163 / 141 010** (N = 15, best of 1..17) |

Two probe bugs found and fixed on the way, both of which produced false
conclusions first: (i) comparing the dropped-digit tail against `"5" + "0" * rest.length`
instead of `rest.length - 1` makes every tie read as "below"; (ii) a negative
value that rounds to zero must still print the sign (`format("%.1f", -0.02)` is
`-0.0`). Both are in the numbers above.

## What the data says (the shape of the rule)

The tie is resolved **neither** by the exact value **nor** by the shortest
decimal, and the two rules disagree in BOTH directions:

* shortest-half-even explains `2.675→2.68`, `1.005→1.00`, `0.15→0.2`,
  `0.145→0.14`, `1.115→1.12`, `2.345→2.34`, `0.615→0.62`, `4.985→4.98`
  (all of them "wrong" for the exact value), and
* the exact value explains `4513171934756.854 → 4513171934756.8` and
  `824810720438.5254 → …52`, where the shortest digit says round up, and
* `format("%.1f", 0.05)` = `0.1` and `format("%.2f", 0.005)` = `0.01` round UP
  where half-to-even on the shortest says keep 0, while
  `format("%.2f", 0.025)` = `0.02` and `format("%.1f", 0.45)` = `0.4` round
  DOWN although their exact values are above the tie too;
* exact dyadic ties are half-even: `%.0f` of 0.5/1.5/2.5/3.5 → 0/2/2/4,
  `%.2f` of 0.125/0.375/0.625 → 0.12/0.38/0.62.

That is David Gay's `dtoa` mode 2/3/4 with the `Bformat`/`aadj` bias (its
`treat exact b / bb as > 1/2` adjustment), which decides the digit against the
value's own binary remainder ratio — Bigint arithmetic, three modes, plus `%a`,
and a `Float64` → digits engine at runtime.

## Conclusion — PARK the rung, do not implement a hybrid

A hybrid (A for ≤ 15 significant digits, B beyond) leaves 163 wrong rows per
141 010 on a random grid, and it is not a rounding rule anyone can state. Every
`%.2f` in the corpus would go through it, so its residual error rate is paid in
**silent DIFFs against baselined PASS programs** — strictly worse than the
honest refusal n132 landed. `test_format_fixed_precision_rounding` is precisely
a rounding-engine test (it pins `%.2f`/`%.1f`/`%.20f`/`%.17f`/`%.0f`/`%.2e`/
`%.3g` ties in one program), so it cannot pass without the engine.

Unblock, cheapest first:

1. port `dtoa`'s mode 2/3/4 rounding (the `aadj` bias included) into the Crystal
   runtime behind a `uses_fmt_float` gate, and re-measure the whole `%f`/`%e`/
   `%g` corpus surface — a multi-hundred-line runtime file, its own probe grid,
   and a full-run re-baseline;
2. or, if only the corpus's own programs matter, restrict the Ruby renderer to
   the narrow shape (a Float directive whose argument is a Float literal and a
   precision ≤ 17) and prove the rule on THAT set — the two refused programs
   need `0.005`, `0.15`, `2.5`/`3.5`/`0.5`, `%.20f` and `%.2e`/`%.3g`, i.e. the
   whole surface, so this shortcut buys nothing for them.

The `to_f` coercion half (`test_format_float_user_to_f_printf`: `V.new.to_f` for
a Float directive) is independent of the rounding rule and still refused: with
the rounding engine in place it is one overload per directive.
