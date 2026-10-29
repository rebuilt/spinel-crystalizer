# Time#iso8601 / #xmlschema / #asctime / #ctime / #httpdate / #rfc2822

Date: 2026-10-29 (iteration 235)
Frontier item: STATE "Next item" #21 — the fixed Time renderings Crystal lacks
(`Time#iso8601` was the first build error of `test_bundle_misc_c_34` after
iteration 233; `xmlschema`/`asctime`/`ctime` were blanket refusals).

## Hypothesis

The remaining Time surface is a fixed text per method, and every directive it
needs is in the verified strftime set from iteration 233. If CRuby and Crystal
agree on the composition, these are one `to_s(format)` each (or a small helper
where the zone spelling differs), measurable over the programs that mention
them.

## Experiment 1 — CRuby vs Crystal

`/tmp/exp/timefmt/probe.rb` prints iso8601/xmlschema/ctime/asctime/httpdate/
rfc2822 for a UTC, a `+09:00`, a `+05:30` and a 1ns instant; `probe.cr` does the
same with `to_rfc3339` and `to_s`.

Findings:

- `ctime`/`asctime` = `t.to_s("%a %b %e %H:%M:%S %Y")` — identical for UTC,
  `+09:00` and the space-padded single-digit day.
- `httpdate` = `t.to_utc.to_s("%a, %d %b %Y %H:%M:%S GMT")`: Crystal's format
  is right but it must convert first (`to_s` on a `+09:00` Time rendered the
  local hour, CRuby renders the GMT one).
- `iso8601`/`xmlschema` = `"%Y-%m-%dT%H:%M:%S"` + fraction + (`Z` if the
  instant is UTC, else `%:z`). **`to_rfc3339` cannot be used**: it converts the
  instant to UTC (a `+09:00` Time printed as `…Z`). Fractions truncate
  (`123456789` with 3 → `123`), a count above 9 appends zeros, a negative count
  means no fraction (all probed).
- `rfc2822` = `"%a, %d %b %Y %H:%M:%S "` + (`-0000` for a UTC instant, else
  `%z`); Crystal's `%z` answers `+0000` where RFC 2822 wants `-0000`.

## Experiment 2 — end to end

`prog3.rb` renders all six for a local `Time.at`, a `Time.at(...).utc` and a
bare `Time.at` (24 lines). Emitted, built, run against CRuby:

- host zone (America/Los_Angeles): **byte-identical**, all 24 lines.
- `TZ=UTC`: the only difference is a *local* Time, where CRuby prints `+00:00`
  (a `Time.at` is not `utc?` even when the offset is zero) and the helper's
  `t.utc?` prints `Z`. Crystal's `to_local` under `TZ=UTC` IS
  `Time::Location::UTC`, so the distinction is not recoverable at run time —
  the same text would need a construction-site "this is UTC" fact. Recorded as
  an open question; the corpus host is PDT and the corpus archive records
  `tz=-` (the host zone), so no corpus program reaches the edge today.

A first probe that derived `u` with `u = t.utc` showed both halves as UTC:
CRuby's `Time#utc` MUTATES the receiver (Crystal's `to_utc` does not). That is
an existing divergence of its own, not part of this rung; the probe was
rewritten to construct each instant separately.

## Experiment 3 — the corpus family

The manifest delta is three programs, all NEW-EMIT (nothing else's text
changed):

```
test_time_asctime            REFUSED -> PASS
test_time_xmlschema          REFUSED -> PASS
test_boxed_time_round_ctime  REFUSED -> BUILDFAIL
```

`test_bundle_misc_c_34` (the iso8601 canary from iteration 233) still
build-fails on `Time#utc` returning a value the emitter does not type as UTC,
not on iso8601 itself, so it does not move.

## Conclusion

Landed: iso8601/xmlschema (Integer fraction count), asctime, ctime, httpdate,
rfc2822; any other shape is a named refusal. +2 PASS, 0 PASS lost.
Expected at HEAD: **PASS 1,110**, DIFF 73, BUILDFAIL 337, REFUSED 6,417.
