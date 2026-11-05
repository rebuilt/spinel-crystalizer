# A splat multiple assignment from a non-literal Array value (1 BUILDFAIL→PASS, 1 exposure)

Date: 2026-11-05 (iteration 673)
Item: `STATE.md` frontier (9), the BUILDFAIL frontier — the survey's
`undefined local variable or method 'r' for top-level`
(`test_method_param_destructure`).

## First measurement

`def rest3((a, *r)); [a, r]; end` with `rest3([1, 2, 3])` emitted

```crystal
def rest3(__destr_p5rest3_0_0 : Array(Int64))
  a = __destr_p5rest3_0_0      # the WHOLE array into `a`
  [a, r]                       # `r` never bound
end
```

The analyzer's destructuring desugar produced the right MultiWriteNode
(`lefts=[a]`, `rest=*r`), but the emitter's splat arm is gated on a LITERAL
array RHS (`nt_kind(val) == NK_ArrayNode`) and on `cr_masgn_real()`, which
deliberately answers 0 for the synthesized `__destr_*` parameter masgn. The
fallthrough then emitted only the plain lefts, dropping the rest.

## Change

`cr_emit_call`/statement MultiWriteNode arm: a new case for a splat assignment
whose RHS is a non-literal Array VALUE — either a real masgn or the
`__destr_*` destructured-parameter source (`destr_src`) — with a rest and no
post targets. It evaluates the RHS once into a temp and emits Ruby's rule
element by element:

```crystal
__sp_mwN = <rhs>
a = __sp_mwN[0]?                                        # nil past the end
r = __sp_mwN.size > 1 ? __sp_mwN[1..] : __sp_mwN[0, 0]   # empty Array of the type
```

## Validation

* `test_method_param_destructure` is byte-identical to CRuby (`3`, `30`,
  `"1:23:4"`, `[1, [2, 3]]`).
* Manifest delta is exactly 2 programs, both emitted and run:
  the target **BUILDFAIL→PASS** and one recorded REFUSED→BUILDFAIL exposure
  (`test_local_read_before_widen`, which the same shape unblocked and which then
  fails at its next seam: `undefined method '[]' for Int64` — a nilable/union
  read, not this arm). **0 PASS regressions.**
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,581 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 278
expected (the one exposure) / REFUSED 7,266**. No inventory row (the target was
a BUILDFAIL).
