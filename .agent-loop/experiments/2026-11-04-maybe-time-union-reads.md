# Time reads on a maybe-Time union receiver

Iteration 634 (2026-11-04), M3 item: the BUILDFAIL row
`boxed_time_round_ctime` (a Time read out of a mixed array).

## Hypothesis

`b = [t, 1][0]` has the emitted type `Int64 | Time`; the Time field arm
requires a statically Time receiver, so `b.round` / `b.ctime` were emitted raw
and failed on the union. A MAYBE-Time receiver should route its
round/floor/ceil through the Time rounding helper and ctime/asctime through a
Time helper, with a non-Time arm that answers Ruby's NoMethodError.

## Commands and probes

```
bin/spinel --target crystal test/boxed_time_round_ctime.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/boxed_time_round_ctime.rb > ref.out; diff -u ref.out got.out
```

Emitted before: raw `b.round()`, `b.ctime()`. Overload dispatch on a union
argument selects the generic overload (probed), so the helpers branch on
`is_a?(Time)` explicitly instead of overloading on the generic side.

## Change

- `cr_expr_may_time()` recognises a statically Time node, an index read of an
  array literal carrying a Time element, a single-write local bound to either,
  and the result of round/floor/ceil on one.
- `cr_expr_is_time_result()` narrows that to the round/floor/ceil RESULT so the
  `to_i` poly arm can defer to the Time translation without rerouting a plain
  union local's `to_i`.
- A may-Time arm routes round/floor/ceil to `sp_time_round_any` (an `is_a?(Time)`
  branch into the existing `sp_time_round`, else Ruby's NoMethodError) and
  ctime/asctime to `sp_time_ctime_any`; the Time field arm accepts a
  Time RESULT receiver so `.nsec`, `.to_i`, etc. on it use the existing
  translations.

## Result

The target is byte-identical to CRuby. Manifest delta is 3 programs
(`test_issue_3089`, `test_time_round_floor_ceil` keep their PASS); the targeted
3-program run moves the target **BUILDFAIL→PASS**, **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD
**PASS 1,547 / DIFF 37 / BUILDFAIL 297**.
