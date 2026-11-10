# 2026-11-09 — restore the baseline: Math.lgamma negative integer poles are +1

## The regression

The driver's full run `20261109-162927` reported two regressions against the
1,726-PASS baseline:

```
REGRESSION  test_issue_3016: PASS -> DIFF
REGRESSION  test_issue_3116: PASS -> DIFF
```

Both programs print `Math.lgamma` at non-positive integers and expect
`[Infinity, 1]` at `-1.0`, `-2.0`, `-3.0`, `-10.0`, and `[Infinity, -1]` only at
`-0.0`. Our emitted programs answered `-1` at every negative integer.

## Diagnosis

Iteration 806 added an override at both lgamma call sites
(`x < 0 && floor(x) == x ? -1 : sp_lgamma_sign(x)`), on a probe that claimed
CRuby answers `-1` at every negative integer pole. That probe is wrong for this
oracle:

```
$ ruby -v                       # ruby 4.0.9 (2026-10-23) +PRISM
$ ruby -e '[-0.0,0.0,-1.0,-2.0,-3.0,-10.0,-0.5].each{|x| p [x, Math.lgamma(x)[1]]}'
[-0.0, -1] [0.0, 1] [-1.0, 1] [-2.0, 1] [-3.0, 1] [-10.0, 1] [-0.5, -1]
```

`test/issue_3116.rb.expected` and `test/issue_3016.rb.expected` say the same, and
the prelude's existing `sp_lgamma_sign` interval rule already implements exactly
that (only `-0.0` is -1 among zeros; negative integers are +1; the negative
intervals alternate). The earlier PASS was a delta-run reused verdict, which the
first full run finally exposed — the same pattern iteration 806 itself
diagnosed, except its replacement rule was also wrong.

Corroboration: the restored emission's manifest hash for `test_issue_3116` is
`557c391a…`, the exact hash the 1,709 baseline was adopted with before
iteration 806 changed the arm.

## Change

Both `Math.lgamma` arms (`cr_emit_call_special` and the receiver-typed arm)
now emit `sp_lgamma_sign(<argument>)` with no pole override. The prelude text is
untouched, so only lgamma callers re-emit.

## Measurement

Manifest delta is exactly 3 programs (`test_issue_3116`, `test_issue_3016`,
`test_math_poly_arg_unbox`), all re-run through the corpus harness: **3 PASS**,
which restores both regressions and holds the third. Verified under BOTH Crystal
1.19.1 (the system binary the driver's run used) and the flake-pinned 1.21.1.

Environment note: the run's `env.txt` shows `Crystal 1.19.1 (2026-01-20)` from
`/run/current-system/sw/bin/crystal`, while the flake pins 1.21.1 and every
earlier run used it. The lgamma difference reproduces identically under both, so
it is not the cause here, but the driver should run the corpus under the pinned
1.21.1 to keep verdicts comparable. No repo change is possible for that.

## Conclusion

Baseline restored. Counts at HEAD: PASS **1,739**, DIFF 32, EXITDIFF 2,
BUILDFAIL 201, REFUSED 7,185 (no count moves — the two regressed programs return
to PASS).
