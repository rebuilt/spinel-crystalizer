# 2026-11-30 — Time#min is the minute of the hour (phase n146)

## Front of the item

The driver's NEXT item named 5 sole-obstacle programs for `Time#min`:

`bundle_misc_c_33`, `time_min_poly_slot`, `time_shift_typeerror`,
`time_new_year_string`, `time_local_before_1900`.

`SPINEL_CRYSTAL_WHYS=1` at HEAD `f21c1724f` confirms all five refuse on ONE
reason, `method 'min' is not available on this receiver (Crystal spells the
minute of the hour `minute`)`, at 1–3 sites each.

## Hypothesis

Ruby's `Time#min` is the minute-of-the-hour accessor; Crystal spells it
`minute` (Crystal's `min` is Enumerable#min, which Time does not have). The
fix is the same rename shape as `mon`/`mday` (iteration ~): a `TY_TIME`
receiver (plus a Time result of `+`/`-`, and a Time element of an all-Time
literal) returns `minute`, and the `{ TY_TIME, "min", ... }` row of
`cr_missing_method` is removed.

Exact source diff (recorded before touching the tree):

```diff
--- a/src/codegen_crystal.c
+++ b/src/codegen_crystal.c
@@ (cr_translate_name, after the tv_sec/gmt? arm ~17435)
+  /* Ruby's Time#min is the minute of the hour; Crystal spells it `minute`
+     (`min` on a Time is Enumerable#min, which Crystal's Time does not have).
+     The same receiver proofs the other Time accessors use: a definite Time, a
+     Time arithmetic result, or an element read of an all-Time literal. */
+  if ((sp_streq(n, "min") || sp_streq(n, "utc_offset") ||
+       sp_streq(n, "gmtoff") || sp_streq(n, "gmt_offset")) && recv >= 0 &&
+      (comp_ntype(g->c, recv) == TY_TIME || cr_expr_is_time_result(g, recv) ||
+       cr_expr_is_time_elem(g, recv)) &&
+      !cr_user_method_ok(g, n, TY_TIME, 0)) {
+    int margc = 0;
+    call_args(g->nt, id, &margc);
+    if (margc == 0) return sp_streq(n, "min") ? "minute" : "offset";
+  }
@@ (cr_missing_method table ~17727)
-    { TY_TIME,   "min",    "Crystal spells the minute of the hour `minute`" },
```

## Measured before landing

`~/.cache/spinel-n146/exp/t1.rb` (`t = Time.at(0).utc; p t.min`) refuses at
HEAD.  `t2.rb` (`box = [t, "x"]; p box[0].min`) emits
`p(box[0_i64]?.min())` verbatim (no refusal) and Crystal reports
`undefined method 'min' for String (compile-time type is (String | Time | Nil))`
— so the POLY element read is a union-member dispatch seam, not this rename.
That is why `time_min_poly_slot` cannot pass on this rung (it mixes both).

## Result

The `min` rename alone made `time_shift_typeerror` PASS and moved the other
four to their next build seam:

| program | after `min` only | after `utc_offset` |
| --- | --- | --- |
| `time_shift_typeerror` | PASS | PASS |
| `time_local_before_1900` | BUILDFAIL `utc_offset` for Time | **PASS** |
| `time_min_poly_slot` | BUILDFAIL `min` for `(String \| Time \| Nil)` | same |
| `time_new_year_string` | BUILDFAIL `Time.new` takes LibC::Timespec | same |
| `bundle_misc_c_33` | BUILDFAIL `wday` for Time | same |

So the rung was widened by one more measured fact that is the SAME accessor
shape: Ruby's `utc_offset` (aliases `gmtoff`/`gmt_offset`) is Crystal's
`offset`, which Crystal 1.19 answers as an Int32 of whole seconds (probed:
`Time.unix(0).to_local.to_utc.offset` is `0`). That is what let
`time_local_before_1900` pass, and it is why the final source arm covers
`min` plus those three names in one zero-argument rename.

Crystal 1.19.1 probes (`~/.cache/spinel-n146/exp`):

- `Time#minute` — the minute of the hour (expected).
- `Time#offset` — Int32 whole seconds; `Time#day_of_week` is a
  `Time::DayOfWeek` ENUM (`Time::DayOfWeek::Thursday`), so Ruby's integer
  `wday` would need `.value`, and `Time#day_of_year` is an Int32 (`yday`).
- `Time#dst?` does NOT exist; the zone is reachable as
  `t.location.lookup(t).dst?` (probed false for UTC). Adding `isdst`/`dst?`
  is therefore a helper/expression rung, not a rename, and is what
  `bundle_misc_c_33` still needs (it also needs `wday`).

## Outcome

- `src/codegen_crystal.c`: `cr_translate_name` gains a zero-argument
  `min`→`minute` / `utc_offset|gmtoff|gmt_offset`→`offset` arm for a proven
  Time receiver; the `{ TY_TIME, "min", ... }` row leaves
  `cr_missing_method`.
- Manifest delta is exactly the five named programs (0 collateral).
- Subset of the five: **2 PASS / 3 BUILDFAIL** (from 0 PASS / 5 REFUSED).
- 3 recorded REFUSED→BUILDFAIL exposures, each at its own measured next seam
  (union-member `min`, `Time.new(String)`, and `wday`/`isdst`).
- New ledger case `time_min_is_the_minute` pins both renames.

