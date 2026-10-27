# 2026-10-27 — Time constructor argument coercion and Time#mon/mday

Items: `test_time_numeric_string_args` (`no overload matches 'Time.utc' with
types String, String, String`) and `test_time_month_name_arg`
(`no overload matches 'Time.utc' with types Int64, String, Int64`), the two
neighbours of iteration 100's constructor rung.

## Measurement (CRuby 4.0.6)

```
Time.utc("2020", "3", "4").year   # 2020     -- numeric strings are accepted
Time.utc(2020, "feb", 4).mon      # 2        -- 3-letter month names, any case
Time.utc(2020, "December", 4)     # ArgumentError -- only the 3-letter form
Time.utc(2020, "3", 4).mon        # 3
Time.local("2021", "5").year      # 2021     -- 2 args: year, month (day 1)
Time#mon / Time#mday              -- aliases of month / day
```

## Change

The constructor helpers now take raw field values: `sp_time_int` accepts an Int
or a numeric String (ArgumentError otherwise) and `sp_time_month` first tries the
3-letter English name (any case) before falling back to the number. `d` defaults
to 1 so the 2-argument form works. The call-site gate is `argc >= 2`.
`cr_translate_name` renames `mon`/`mday` to Crystal's `month`/`day` for a TY_TIME
receiver (a user-defined method keeps its name).

## Result

- `test_time_numeric_string_args`: BUILDFAIL → PASS.
- `test_time_month_name_arg`: BUILDFAIL → PASS (including the "December" →
  ArgumentError line).
- `test_issue_3099`: still PASS (the fields are coerced and validated).
- Manifest changed for 4 programs, 3 PASS; `test_time_compare_nontime` keeps its
  BUILDFAIL on the `Time#<=>` non-Time seam. Gate green.
