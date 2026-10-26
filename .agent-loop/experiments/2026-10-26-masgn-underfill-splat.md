# 2026-10-26 — multiple assignment: real vs parameter, literal underfill and splat

- Date: 2026-10-26 (driver iteration 14 / loop 55)
- Item: real masgn vs block-parameter underfill (the M3 queue's item 3).
  Targets: `test_massign_underfill_nil`, `test_destructure_splat_underflow`
  (+ `test_massign_nil_underflow`, found while probing).
- Context: iteration 39's broad underfill fix regressed 22 baselined PASSes
  because it also rewrote the synthetic `MultiWriteNode` a destructuring
  **block parameter** lowers to (`|(lo, hi)|` emitted `lo = nil; hi = nil`).

## Role test

The parent map cannot separate every case: for `def m((a, b))` / `|(a, *r)|`
the desugarer emits a `MultiWriteNode` whose parent is an ordinary
`StatementsNode`, exactly like a real assignment. What distinguishes it is the
**RHS**: the synthesized parameter local `__destr_<n>_<k>` and a `node_line` of
0. `cr_masgn_real` returns 0 for (a) a parent that is a block/parameter node,
(b) a value local named `__destr_*`, (c) a node with line 0. Probed with a
temporary line dump; the synthesized nodes are `value=LocalVariableReadNode
__destr_2_0 line=0`, real ones carry a source line and no `__destr_` value.

## Literal-RHS exact destructuring

A real multiple assignment whose RHS is an array **literal** has a known
length, so Ruby's underfill and splat split are emitted exactly:

```crystal
__sp_mw1 = [1, 2, 3, 4]      # evaluated once, in order
a = __sp_mw1[0]
b = __sp_mw1[1, 2]           # post-splat slice: start = max(len - post, pre)
c = __sp_mw1[3]
```

- a target past the literal's length is `nil` (Ruby underfill);
- post-splat targets take from `start = max(len - post, pre)`, never an element
  a pre target already took — CRuby's rule, probed:
  `w, *x, y, z = [1,2]` → `1, [], 2, nil`; `a, *b, c = [1]` → `1, [], nil`.
- an empty literal assigns nil to every fixed target; with a splat it is
  refused by name (the splat would have no element type).

Targets may be locals or ivars (`a, *b, @c = [1]`); the ivar's analyzer type
already carries the nil arm in the probed program. A non-local/non-ivar target
falls through to the old path, which refuses it.

## Non-literal splat

The old general path emitted only the pre-splat `lefts` and **silently dropped**
the rest and post targets. A real splat masgn whose RHS is not a literal is now
a named refusal:

> a splat multiple assignment whose right side is not a literal (the split is
> only known at run time)

## Result

```
test_massign_underfill_nil     BUILDFAIL -> PASS
test_massign_nil_underflow     BUILDFAIL -> PASS   (bonus: literal underfill)
test_destructure_splat_underflow  BUILDFAIL -> REFUSED
test_local_read_before_widen      BUILDFAIL -> REFUSED
```

Manifest changed for 7 programs; emitted 1,343 → 1,341, refused 6,596 → 6,598.

Re-ran every changed program and the 23-file block-parameter subset (the shape
that regressed at iteration 39): the two baselined PASSes in the list
(`test_masgn_locals_promoted_to_bignum`, `test_multi_return`) stay PASS, and all
5 PASSes of the block-parameter subset stay PASS. No regression.

Expected corpus: **PASS 892, DIFF 73, BUILDFAIL 374, REFUSED 6,598**. At the
next adoption: remove the `array_gap_is_nil` **and** `zip_block_nil_elem`
structural rows and add the `gc_roots` oracle-drift row.
