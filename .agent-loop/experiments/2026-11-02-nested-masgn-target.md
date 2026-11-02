# 2026-11-02 — a nested multiple-assignment target (+1 PASS)

Iteration 502. `print`/`p` routing was measured first and is already correct for
render-only parameters (a probe with `print v` / `p v` / `puts v` over an SpStr,
an Integer and nil matches CRuby), so that item closed as a no-op. The turn then
took the survey's `a multi-assign with a non-local target` bucket (23
sole-obstacle programs).

## Measured

The bucket's shapes were sampled by line: index targets (`a[0], a[1] = ...`), one
nesting level (`(t, u), v = [s, 1], 2`), deeper nesting, `(@a, @b), c = pair`,
and block-parameter destructuring. The first honest slice is **one level of
nesting with all-local leaves**.

Debugging notes (found by a temporary print, removed):

- the analyzer's node table has no enum kind for a nested target; the Prism type
  string `MultiTargetNode` is the only handle;
- the RHS of `(t, u), v = [s, 1], 2` arrives as ONE `ArrayNode` in `value` (the
  `rights` list is empty), so the destructuring reads its `elements`.

## Change

For a MultiWriteNode whose targets are all local or one-level-nested-local, with
no rest/post target and a single Array-literal RHS whose element count matches:

    (t, u), v = [s, 1], 2
    #  __spmv0 = s        (the nested literal's elements, in order)
    #  __spmv1 = 1
    #  t = __spmv0 ; u = __spmv1
    #  v = 2

Each RHS element is bound to a temp ONCE, in Ruby's left-to-right order, and the
types stay exact (a union array would make the later `t << "!"` fail). Elements
must be plain reads/literals: `x, (y, z) = s.upcase!, [s.upcase!, +"i"]` binds a
nilable `String?` and is refused rather than emitted (measured: it turned into
`sp_store_any(nil, ...)`).

## Result

`test_string_nested_masgn_target` REFUSED→**PASS** (byte-identical: the shared
mutable String is appended through the destructured name). `multi_nested_target_effects`
and `string_nested_masgn_deep` keep their baseline REFUSED status. Manifest delta
is EXACTLY that one program.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
that one row, DIFF inventory unchanged, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,449**, DIFF **90**, BUILDFAIL **316**, REFUSED
**7,302**.
