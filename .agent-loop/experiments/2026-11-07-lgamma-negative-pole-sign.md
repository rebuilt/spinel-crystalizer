# Restore the baseline: Math.lgamma's negative integer poles are sign -1 (iteration 806)

The driver's full run `20261107-164924` reported one regression against the
1,709 baseline: `test_issue_3116` PASS -> DIFF (`crystal-corpus-gate: FAIL`).
This iteration restores that PASS before any new feature work.

## Diagnosis

`test_issue_3116` prints `Math.lgamma` at `-0.0, 0.0, -1.0, -2.0`. The emitted
`.cr` is byte-identical to the one the 1,709 baseline was adopted with
(sha256 `557c391a...`, the same hash in both runs' `meta.tsv`), so no recent
emitter change caused it: the earlier PASS came from the delta corpus's reused
verdict, and the first FULL run exposed the latent divergence.

CRuby 4.0 answers `-1` for the sign at every NEGATIVE integer pole
(`-1.0`, `-2.0`, `-3.0`, `-4.0`), where the prelude's `sp_lgamma_sign` interval
rule answers `+1` at the even ones. Probed:

```
ruby -e '[-1.0,-2.0,-3.0,-4.0,-0.5,-1.5,-2.5].each{|x| p [x, Math.lgamma(x)[1]]}'
# -1, -1, -1, -1, -1, 1, -1
```

## Change

Both `Math.lgamma` call sites now override the helper at the negative integer
poles: `x < 0 && x.floor == x ? -1 : sp_lgamma_sign(x)`. The unconditional
prelude text is untouched, so only programs that call `Math.lgamma` re-emit.

## Measurement

Manifest delta is exactly three programs, all run through the corpus harness:
`test_issue_3116` PASS restored, `test_math_poly_arg_unbox` holds PASS,
`test_issue_3016` holds BUILDFAIL. 0 PASS regressions, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

The full run's other counts (PASS 1,716, DIFF 33, BUILDFAIL 214, REFUSED 7,194)
match HEAD minus this one program, so the fix restores HEAD to **PASS 1,717 /
DIFF 32 / BUILDFAIL 214 / REFUSED 7,194**. The run is not adopted as a
baseline (it predates the fix); the next full run confirms it.
