# Time#wday / #yday / #isdst, Time.new(year), and `p <time>`: +1 PASS

Date: 2026-12-04 (iteration 4 of the 2026-12-04 run, phase n255)

## Hypothesis

With the assigned `Hash#key?` item measured and parked (see
`2026-12-04-boxed-hash-keyp.md`), the next bounded item came from the BUILDFAIL
survey over `.agent-loop/corpus/20261204-150030`: the singleton
`undefined method 'wday' for Time` (`test_bundle_misc_c_33`). The program also
uses `yday`, `isdst`, `dst?`, `Time.new(2026)` and `p <time>`. Crystal has
`day_of_week` (ISO enum, Monday=1..Sunday=7), `day_of_year`, a zone with `dst?`,
no `Time.new(Int64)` field overload, and a `Time#inspect` that writes `…Z`
(UTC) / ` -07:00` (local) where Ruby writes ` UTC` / ` -0700`. If each shape is
translated, the program should be byte-identical.

## Measurement

Emitter changes:

1. `wday` -> `(recv).day_of_week.value.to_i64 % 7`;
2. `yday` -> `(recv).day_of_year.to_i64`;
3. `isdst` AND `dst?` -> `(recv).zone.dst?` (Crystal's Time itself has no
   `dst?`; its `Time::Location::Zone` does);
4. `Time.new(<single integer>)` -> `sp_time_local(<year>, 1)`. Crystal's
   one-argument overload is a `LibC::Timespec`, so `Time.new(2026_i64)` does not
   compile. A single STRING argument parses the text in Ruby and is deliberately
   not claimed (the existing `test_time_new_year_string` keeps its shape).
5. A `p`/`pp` argument the analyzer types `TY_TIME` sets `uses_time_inspect`, and
   that helper block now also emits `struct Time; def inspect(io); io <<
   sp_time_inspect(self); end; end`. Crystal's own inspect differs for every
   Time (UTC `Z` for `UTC`, `-07:00` for `-0700`), so the reopen only moves
   programs that were already DIFF or that were refused.

Probes: `crystal run` confirmed the enum numbering (`value % 7`), `zone.dst?`,
and that the reopen prints `1970-01-01 00:00:00 UTC` / `2026-05-16 09:30:15
-0700`, matching CRuby.

## Result after the change

- `test_bundle_misc_c_33` BUILDFAIL -> **PASS**, byte-identical to its
  `.expected` (live CRuby).
- Manifest delta is exactly 4 programs: the target, plus
  `test_time_operand_type_errors` (PASS, its `p(t + t)` is typed Time so the
  reopen is emitted; the call raises before printing),
  `test_time_year_zero_padded` (DIFF -> DIFF; it already emitted
  `sp_time_inspect`, now also gets the reopen), and `test_time_new_year_string`
  (BUILDFAIL -> BUILDFAIL; its `Time.new(2021)` integer site now builds
  `sp_time_local(2021, 1)`, the STRING site is the remaining seam).
- Targeted corpus harness over 240 programs (every `*time*`/`*date*` file, every
  `.wday`/`.yday`/`.isdst`/`.dst?` user and every `Time.new` user): the ONLY
  status transition is the target's BUILDFAIL->PASS; 57 other PASSes held, the
  2 DIFFs held, 4 BUILDFAILs held, 176 REFUSEDs held.

0 regressions, 0 new DIFF.
