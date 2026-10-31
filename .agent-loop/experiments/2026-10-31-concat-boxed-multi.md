# Iteration 363: multi-argument `concat` onto the boxed carrier (+1 PASS)

## Hypothesis

The largest surviving BUILDFAIL cluster is four programs whose first error is
`Pointer(…)#copy_from` inside Crystal's own `Array#concat`. One of them,
`test_concat_source_evaluated_once`, does not reach `concat` through a bare
parameter: `b = []; b.concat(src, src)` has a PINNED (boxed) receiver, so the
multi-argument fold `sp_concat_n(b, src(), src())` still calls
`r.concat(x)` with `r : Array(SpValue)` and `x : Array(Int64)`, which Crystal
rejects. Iteration 361 added `sp_concat_any` for the ONE-argument form only.

## Experiments

1. Emission confirmed the split: `a.concat(src())` on the concrete `[0]` is
   fine, `sp_concat_n(b, src(), src())` on the boxed empty literal is not.
2. A boxed multi-argument helper has to keep the snapshot rule too, so it dups
   each source before appending and boxes each element:
   `sp_concat_n_any(r : Array(SpValue), *args)`.
3. The helper first failed on `"abc".bytes` (`Array(UInt8)`):
   `Error: ambiguous call, implicit cast of UInt8 matches all of Float64, Int64,
   Int32` — `sp_box` has exact overloads for Int32 but not UInt8, and UInt8
   implicitly casts to both Int64 and Float64. An exact overload
   `sp_concat_any(a, other : Array(UInt8))` that boxes `x.to_i64` wins overload
   resolution and renders the byte as Ruby's Integer.

## Result

`test/concat_source_evaluated_once.rb` now builds and is byte-identical to CRuby
(eleven lines: the snapshot counters, the bytes concat, the mixed-kind concat).
Manifest delta is four programs: the new helper is emitted only by programs that
already used `sp_concat_any`/`sp_concat_n`, and a targeted run over exactly
those gives `test_concat_source_evaluated_once` BUILDFAIL→**PASS** with every
other status held (`test_concat_boxed_source` PASS, and the two
iteration-361 gains still PASS). The other three programs of the
`Pointer#copy_from` cluster reach `concat` through PARAMETERS
(`Array(Int64)#concat(Array(Float64))`, `Array(Int64|String)#concat(Array(Int64|Symbol))`,
`Array(Int64)#concat(Array(Int64|Nil))`) — the poly/nil boundary rung, parked in
`BLOCKERS.md`. No new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

The multi-argument `concat` fold now has a boxed-carrier form, so a pinned array
receiver accepts concrete sources. Expected at HEAD: PASS 1,250, DIFF 66,
BUILDFAIL 307, REFUSED 6,314.
