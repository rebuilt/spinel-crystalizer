# 2026-11-01 — a heterogeneous literal reaching a mutating parameter is boxed (1 PASS)

## Item

`test_poly_array_concat_unshift_rindex`:

```ruby
def cat(a, b); a.concat(b); end
def cat_typed(a); a.concat([9, 8]); end
def un(a); a.unshift(:z, 0); end
def selfcat(a); a.concat(a); end
def mut; a = [1, "x"]; a.concat([:y]); a; end
p cat([1, "x"], [:y, 2])
...
```

The parameters are untyped, so Crystal specialises them from the call sites: the
receiver is an `Array(Int64 | String)` and the argument an `Array(Symbol | Int64)`
or `Array(Int64)`, and `Array#concat` has no such overload.

## Change

The iteration-409 poly-array machinery is extended to a heterogeneous literal at
a mutating parameter:

- `cr_boxed_array_src` treats a non-empty literal whose elements have more than
  one kind (or include nil) as a boxed source, provided every element has an
  `sp_box` overload. Empty literals are excluded: the empty-array pin already
  owns their spelling, and including them exposed a pre-existing `case/when`
  identity DIFF.
- `cr_scan_poly_array_params` marks a parameter only when the callee body
  actually writes elements (`<<`/push/unshift/insert/concat/`[]=`/map!) or
  stores it into an ivar (`@a = a`, the constructor-parameter widening of
  #4480). The write may sit inside a block, so it is resolved to the reader's
  OWNER scope; a read-only parameter (`rindex`, `each`, `size`) stays native.
- A direct array-literal argument of such a parameter is emitted as the boxed
  carrier (`[sp_box(e), ...] of SpValue`).
- `cr_literal_store_widens` also widens a heterogeneous in-scope literal when a
  later store introduces a kind not among its elements (`mut`).
- `sp_concat_any` snapshots its source (`other.dup`), so `a.concat(a)` cannot
  grow the array it is iterating (`selfcat`).

## Regressions caught before landing

- The first body-write scan required the call's innermost scope to equal the
  method scope, which missed writes inside the scan block: six iteration-400/404
  PASSes (`scan_pattern_rebinds_subject`/`_stmt`, the two
  `scan_param_subject_*`) regressed, and the iteration-409
  `typed_array_kept_by_ivar_*` PASSes turned REFUSED. Resolving the read to the
  parameter's owner scope, and preferring `Array(SpStr)` when a parameter is
  both SpStr-array and poly-array, restores all six.
- The constructor `@a = a` has no element write, so the body-write condition
  alone dropped the `typed_array_kept_by_ivar_*` box; an ivar-store flow is
  part of the condition now.
- Empty literals as boxed sources unblocked `test_case_when_typed_eq_identity`
  into a new DIFF (its `when pa` uses `==` where Ruby uses identity); excluding
  them keeps that program REFUSED.

## Result

Manifest delta is 15 programs: `test_poly_array_concat_unshift_rindex`
BUILDFAIL→**PASS**, byte-identical to CRuby on all eight lines; six baselined
PASSes in the set hold; eight stay BUILDFAIL or REFUSED, with two
REFUSED→BUILDFAIL exposures (`test_array_set_ops_poly_operand`,
`test_singleton_parent_object_poly_dispatch`). No baselined PASS changed status;
no new DIFF. Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,351**, BUILDFAIL 341, REFUSED 7,360.
