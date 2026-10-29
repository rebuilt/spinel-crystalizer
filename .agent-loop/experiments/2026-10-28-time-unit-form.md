# 2026-10-28 — the Time unit form and the rest of the surface (+1 PASS)

## Landed

**`Time.at(sec, num, :unit)`** — the three-argument unit form: the second
argument is scaled by a literal unit (`millisecond`/`msec` = 1e6 ns,
`microsecond`/`usec` = 1e3, `nanosecond`/`nsec` = 1, `second`/`sec` = 1e9) and
the result is `Time.unix_ns((sec).to_i64 * 1e9 + (num).to_i64 * mult).to_local`.
A non-literal unit is refused, as is every other shape the arm does not cover —
which restores the pre-199 status of `time_at_unit_form` /
`time_to_f_nanosecond_count` (REFUSED, not BUILDFAIL).

## Measured and left

- **An unknown literal unit** (`:milliseconds`) is `ArgumentError` with Ruby's
  exact text (`unexpected unit: milliseconds`); emitting that raise makes
  `time_at_unit_form` **DIFF**, because the program also prints `to_f` values and
  Crystal renders small floats as `5.0e-7` where Ruby prints `5.0e-07`. That is
  the Float renderer, not Time, so the raise is not emitted and the program stays
  REFUSED. (Recorded for a future `Float#to_s` rung.)
- `subsec` needs a Rational; `Time#eql?` on a boxed Time hits the `eql?` arm's
  poly guard (the parked family).

## Result

The 11 sole-obstacle `Time.at` programs: **5 PASS / 3 BUILDFAIL / 3 REFUSED,
0 DIFF** (adding `time_at_subsecond_carry`). The one baselined-PASS program that
calls `Time.at` (`crystal_stdlib_remaps`) still PASSes, and the manifest diff is
the three programs whose emission changed (all baselined REFUSED).

The rejection canary now asserts the Time-shaped refusal that the arm itself
produces for `p Time.at(0, in: "+09:00")` ("Time.at in a form this backend does
not model") — the same shape, with the message the code now emits.

Expected adopted-relative counts: **PASS 1,047**, DIFF 71, BUILDFAIL 317,
REFUSED 6,502.
