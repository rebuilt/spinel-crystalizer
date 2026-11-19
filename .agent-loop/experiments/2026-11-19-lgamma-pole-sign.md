# 2026-11-19 — Math.lgamma's sign at a negative integer pole (baseline restore)

**Item.** The driver's full run `20261119-094104` failed the corpus gate with
exactly two regressions, both PASS -> DIFF:

```
REGRESSION  test_issue_3016: PASS -> DIFF
REGRESSION  test_issue_3116: PASS -> DIFF
```

and the run's `inventory-check.txt` names them among the unclassified DIFFs.
`logs/test_issue_3016.diff` shows the whole difference in the sign slot:

```
+[Infinity, -1]     (ours)
+[Infinity, -1]
 [Infinity, 1]      (CRuby)
 [Infinity, 1]
 [Infinity, 1]
```

**Hypothesis.** The sign rule in `sp_lgamma_sign` — iteration 886 changed the
exact-pole arm to `-1` ("CRuby answers -1 at EVERY negative integer pole"). The
committed `.expected` files for both programs say `1`.

**Command.**

```sh
ruby -v   # ruby 4.0.9 (2026-10-23 revision 3e93b23afc) +PRISM [x86_64-linux]
ruby -e 'xs=[-0.0,0.0,-1.0,-2.0,-3.0,-4.0,-5.0,-10.0,-11.0,-100.0,-0.5,-1.5,
  -2.5,-3.5,-4.5,-10.5,-1.0000000001,-0.9999999999,0.5,1.0,5.0]
  xs.each { |x| r=Math.lgamma(x); puts "%-18s %s %s" % [x.inspect,r[0],r[1]] }'
ruby -e '[-1e17,-1e18,-1e300,-1e308,-Float::INFINITY].each { |x|
  puts "%-12s %s" % [x.inspect, (Math.lgamma(x) rescue "#{$!.class}").inspect] }'
```

**Result.**

```
-0.0   Infinity -1      -0.5  1.2655121234846454  -1     0.5   0.5723649429247001  1
 0.0   Infinity  1      -1.5  0.8600470153764809   1     1.0   0.0                 1
-1.0   Infinity  1      -2.5 -0.05624371649767407 -1     5.0   3.1780538303479458  1
-2.0   Infinity  1      -3.5 -1.309006684993042    1
-3.0   Infinity  1      -4.5 -2.8130840817693166  -1
-5.0   Infinity  1     -10.5 -15.14727059071784   -1
-100.0 Infinity  1     -1.0000000001  23.02585084715781   1
-1e17  Infinity  1     -0.9999999999  23.025850847242367 -1
-1e300 Infinity  1     -Infinity -> Math::DomainError
```

**Conclusion.** Iteration 886's premise is DISPROVED: CRuby 4.0.9 answers the
sign **+1 at every negative integer pole** — including an integer-valued
`-1e300` — and `-1` only at negative zero. The exact rule the oracle exhibits:

| receiver | sign |
| --- | --- |
| `-0.0` | `-1` |
| `x >= 0` (pole `+0.0` included) | `+1` |
| `x < 0`, `x == x.floor` (any negative integer pole) | `+1` |
| `x < 0`, non-integral, `floor(x)` odd | `-1` |
| `x < 0`, non-integral, `floor(x)` even | `+1` |

which is what iteration 826 measured and what `test/issue_3016.rb.expected`
("poles at non-positive integers are exactly [Infinity, 1]") and
`test/issue_3116.rb.expected` record. The fix is the pole arm:
`return -1 if f == x` -> `return 1 if f == x`. The arm must stay BEFORE
`(f.to_i % 2 ...)` because `(-1e300).floor.to_i` overflows Int64.

The helper sits in the unconditional prelude (`bin/spinel --target crystal
test/struct_kw.rb -S | grep -c sp_lgamma_sign` -> 1 for a program that never
calls it), so the manifest re-hashes every emitted program — that is why
iteration 886 left it un-gated, and no gate is added here.
