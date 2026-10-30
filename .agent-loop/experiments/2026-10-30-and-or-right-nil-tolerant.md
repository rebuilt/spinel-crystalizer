# `&&`/`||` right operands are nil-tolerant reads (iteration 289)

## Hypothesis

Iteration 288 left `test_and_nullable_container_poly` a DIFF: `v = items &&
items[idx]` on a nullable poly array raised IndexError for `idx=5`, where Ruby
answers nil (Array#[] out of range). The emitted right operand was
`items[idx]` (asserting) instead of `items[idx]?`.

Ruby's `&&`/`||` answer the right operand's VALUE, so a read in that position is
a nil-tolerant consumption site — exactly what `g->nil_ok` expresses for p/puts
arguments and the `[]` receiver position. The OrNode arm already set it for its
LEFT operand (a nil left means "evaluate the right"); the right operand was
missing on both arms.

## Change

The AndNode and OrNode arms now emit their right operand with `g->nil_ok = 1`,
so an index read there takes the `[]?` form and out-of-range answers nil. A call
on such a read still asserts (the tolerance is only for the value position).

## Result

The manifest delta is exactly one program, and it is the one the change targets:

```
DIFF -> PASS  test_and_nullable_container_poly
```

The iteration-288 debt row for it is therefore not needed. No PASS lost; the
ledger and the full gate are green. Expected at HEAD: **PASS 1,168**, DIFF 56,
BUILDFAIL 314, REFUSED 6,399.
