# 2026-10-25 — `Integer#step(limit)` with limit below the start

- Date: 2026-10-25 (iteration 22)
- Corpus key / file: `test_float_step_to_a` (DIFF, float-math)
- Hypothesis: one numeric lowering divergence; everything else in the program
  already agrees.
- Cheapest discriminating test: emit/build/diff the target, then standalone
  Crystal probes of `Int#step` direction.

## Evidence

The emitted program used Crystal's named form `n.step(to: limit)` for Ruby's
`n.step(limit)`. Ruby's default step is **+1**, so a limit BELOW the start
yields nothing: `5.step(1).to_a == []`. Crystal's `Int#step` infers the
direction from the limit and descends:

```crystal
5_i64.step(to: 1_i64).to_a   # [5, 4, 3, 2, 1]
5_i64.downto(6_i64).to_a     # []                (empty iterator)
```

That was the only differing line; `1.0.step(...)` (Float) already agrees, and
the Integer ascending and float-step cases matched.

## Change

For a blockless Integer receiver with one `step` argument (no explicit step),
bind the receiver and limit once and pick the empty iterator when the limit is
below the start:

```crystal
(__sp_st0_a = <recv>
 __sp_st0_b = <limit>
 __sp_st0_a > __sp_st0_b ? __sp_st0_a.downto(__sp_st0_a + 1_i64)
                          : __sp_st0_a.step(to: __sp_st0_b))
```

Both branches are `Iterator(Int64)`. An explicit step (`n.step(limit, by)`) and
the Float receiver keep the existing named mapping; the block form keeps the
native step (its direction bug with a below-start limit is separate).

## Result

- Target: DIFF → **PASS** (all 8 lines).
- Manifest changed for exactly three programs: the target and two baselined
  PASSes (`test_int_loop_to_max`, `test_range_step_endless`), both re-run and
  **stay PASS**.
- 3-file subset: 3 PASS.

## Follow-up

The block form `5.step(1) { }` still lets Crystal descend (Ruby yields nothing);
it needs the same guard wrapped around an `.each`. Tracked here, not fixed.
