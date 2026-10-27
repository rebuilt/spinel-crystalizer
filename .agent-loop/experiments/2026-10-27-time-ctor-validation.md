# 2026-10-27 — Time.utc/local/new field validation

Item: `test_issue_3099` (BUILDFAIL, `wrong number of arguments for 'Time.new'`).

## Measurement (CRuby 4.0.6)

```
Time.utc(2020,13,1)        # ArgumentError (mon out of range)
Time.utc(2020,1,32)        # ArgumentError (mday out of range)
Time.utc(2020,2,30).month  # 3 (a valid day-of-month outside the month normalizes)
Time.utc(2020,1,1,25)      # ArgumentError (hour out of range)
Time.utc(2020,12,31,23,59,60).year  # 2021 (a 60th second rolls)
Time.utc(2020,1,1,23,60)   # ArgumentError (min out of range)
```

Crystal's `Time.utc` normalizes every field silently and `Time.new` takes a
Timespec.

## Change

`Time.utc/local/new` with 3–6 numeric fields emits `sp_time_utc`/`sp_time_local`:
range checks on month/day/hour/minute/second (ArgumentError), then the value is
anchored at the 1st of the month and shifted by `(d-1)*86400 + h*3600 + mi*60 +
s` seconds, so Feb 30 normalizes and a 60th second rolls. `Time.new` uses the
local zone.

## Result

- `test_issue_3099`: BUILDFAIL → PASS (all ten lines including both clock
  rollovers).
- Manifest changed for 4 programs; the other three keep their status. Gate green.
