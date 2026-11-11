# Baseline restore — `Math.lgamma`'s sign at negative integer poles (oracle drift)

Date: 2026-11-10 (iteration 6 of this driver's loop; iteration 886 of the loop)
Item: driver-flagged regression. Run `20261110-191314` reported
`crystal_corpus_gate.sh` FAIL with two regressions:

```
REGRESSION  test_issue_3016: PASS -> DIFF
REGRESSION  test_issue_3116: PASS -> DIFF
```

## Diagnosis: the ORACLE moved, not the emitter

Both programs differ on the same line — `Math.lgamma(x)`'s SIGN at a negative
integer pole:

```
test_issue_3116.diff           ref            got
  Math.lgamma(-1.0)            [Inf, -1]      [Inf, 1]
  Math.lgamma(-2.0)            [Inf, -1]      [Inf, 1]
```

The committed emission is unchanged (`git diff` over the manifest of the
iteration-885 commit does not name either program, and the corpus work files
for both are byte-identical to HEAD's emission), so the divergence is in the
reference interpreter:

```sh
ruby -v     # ruby 4.0.9 (2026-10-23 revision 3e93b23afc) +PRISM [x86_64-linux]
ruby -e 'p Math.lgamma(-1.0); p Math.lgamma(-2.0); p Math.lgamma(-0.0); p Math.lgamma(0.0)'
# [Infinity, -1]
# [Infinity, -1]
# [Infinity, -1]
# [Infinity, 1]
```

The helper's comment recorded iteration 826's opposite conclusion ("CRuby
answers sign +1 at -1.0/-2.0/…, -1 only at -0.0"), which was measured against the
Ruby that ran that iteration; the driver's current `ruby` (4.0.9) answers -1 at
EVERY negative integer pole, including -0.0, and +1 at +0.0.

Measured over the full sign surface:

```
-0.0 -> -1    0.0 -> 1    -1.0 -> -1   -2.0 -> -1   -3.0 -> -1   -10.0 -> -1
-4.0 -> -1    -0.5 -> -1  -1.5 -> 1    -2.5 -> -1   0.5 -> 1     5.0 -> 1
```

The interval rule already in the helper (`floor(x)` odd -> -1) reproduces every
non-integer row exactly; only the integer-pole special case was wrong.

Note: `test/issue_3016.rb.expected` and `test/issue_3116.rb.expected` agree with
the OLD convention, so they are stale against Ruby 4.0.9. They are not touched
(the rule is that CRuby is the oracle and `.expected` files are not edited by
this loop); the Crystal corpus compares against live CRuby.

## Fix

One line in the (unconditional) prelude helper:

```diff
   return 1 if x >= 0
   f = x.floor
-  return 1 if f == x
+  return -1 if f == x
   (f.to_i % 2 == 0) ? 1 : -1
```

A gate on a `uses_lgamma` flag was tried first and REVERTED: the helper lives in
the unconditional prelude, so removing it from the 2,007 programs that do not
call `lgamma` changes their emitted text anyway — the manifest delta is the
whole corpus either way (2,009 programs), and the gate only added a flag and a
divergence risk between the flag and the two call sites.

## Validation

The manifest changes for all 2,009 emitted programs (the prelude is shared), so
the delta was reviewed rather than subset-verified: diffing an arbitrary
non-`lgamma` program (`test/issue_3211`) against its previous emission shows
exactly one line, the fixed `return -1 if f == x`. The six corpus programs that
mention `lgamma` were re-run through the corpus harness and every one matches the
baseline, with both regressions restored:

```
PASS  test_issue_3016      (was DIFF)
PASS  test_issue_3116      (was DIFF)
PASS  test_math_fn_nil_typeerror, test_math_poly_arg_unbox
REFUSED test_builtin_arity_class_methods, test_numeric_tower_remainder
```

The gate is green (manifest PASS, inventory PASS at 32 rows, ledger
agree=109 refuse=18 diverge=2). The next FULL run must re-baseline the manifest
and re-run the whole corpus (an unconditional prelude edit cannot be validated
by a subset).
