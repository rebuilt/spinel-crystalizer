# `test/array_spaceship` — elementwise Array `<=>` and a self-holding array

Iteration 954. Item from STATE's `## NEXT` at iteration 953.

## Hypothesis (from the handoff)

Ruby's `Array#<=>` compares ELEMENTWISE and answers nil when a pair of elements
is not comparable. Crystal's `Array#<=>` binds both element types at compile
time, so `Array(Int64)#<=>(Array(String))` fails inside `Number#<=>` with
`expected argument #1 to 'Int64#>' to be … not String`.

## Measurement

`bin/spinel --target crystal test/array_spaceship.rb -S` emits (line numbers in
the emitted file):

```
1759: p(ints([1_i64, 2_i64]).not_nil! <=> strs(["a"]).not_nil!)   <- the build error
1760: p(sp_cmp_nil_any(polys([1_i64, "a"]), polys([1_i64, "b"])))  <- already dispatched
1765: r = polys([1_i64, "two"])
1766: sp_nil_recv(r, "push").tap { |__spz0| sp_store_any(__spz0, r); }
1767: p(sp_cmp_nil_any(r, r))
```

So the poly-array comparisons already reach `sp_cmp_nil_any`; only the two
DIFFERENT-element-type typed arrays (`Array(Int64)` against `Array(String)`) use
the native `<=>`.

The `crystal build` error after that is a SECOND seam: `r` is
`Array(Int64 | String)` (`polys` is unannotated, so Crystal monomorphizes it
from the call-site literal) and `sp_store_any` has no overload for
`(Array(Int64 | String), Array(Int64 | String))` — Ruby's `r.push(r)` puts the
array INSIDE itself, which no typed Crystal container can hold.

A third seam: with `r` as `Array(SpValue)`, `p(r <=> r)` recurses through
`sp_cmp_any`'s Array arm (element 2 is the array itself) and answers nil
(`sp_cmp_user` raises ArgumentError, caught by `sp_cmp_nil_any`), while Ruby
answers 0 — its `rb_exec_recursive_paired` guard returns 0 for the same pair.

## Hand patch (proof the decomposition is exactly three pieces)

```
p(sp_cmp_nil_any(ints([1_i64, 2_i64]), strs(["a"])))   # piece 1
def polys(a)  (unannotated; the argument literals are boxed)
r = polys([sp_box(1_i64), sp_box("two")])              # piece 2
  sp_cmp_any's Array arm: return 0 if x.same?(y)       # piece 3
```

`crystal build --release` succeeds and `diff -u` against live CRuby is EMPTY
(14 lines: `-1 1 0 1 -1 -1 1 -1 1 -1 -1 nil 0 0`).

Two further probes:

- Removing the identity guard builds but prints `nil` on the last line
  (`p(r <=> r)`), i.e. the guard is required.
- Boxing only the CALL-SITE LITERALS (leaving `def polys(a)` unannotated) is
  enough; annotating the parameter is not needed. So the local's binding is the
  only place the carrier has to change.

## Conclusion (the rung)

1. `<=>` between two CONCRETE arrays whose element kinds are the
   numeric/String cross pair goes through `sp_cmp_nil_any` (Ruby's nil).
   `Array(Int64) <=> Array(Float64)` keeps the native call: Crystal compares
   the element pair and Ruby's answer agrees; an object array keeps it too,
   because its element `<=>` is the class's own.
2. A local that is STORED INTO ITSELF (`r.push(r)`, `r << r`, …) and whose
   value is a fresh array (a literal, a fresh-array call, or an argument-
   forwarding method called with an array literal) binds through
   `sp_boxed_arr(...)`, so the local really is `Array(SpValue)` and the store's
   `sp_store_any` has its overload.
3. `sp_cmp_any`'s Array arm answers 0 for the identical pair, Ruby's recursion
   guard.

## Residual (no corpus program)

`x.same?(y)` covers the same-object pair only; two DISTINCT arrays holding
themselves still recurse without bound, where Ruby's paired-recursion guard
terminates. A self-holding local bound to an ARRAY LITERAL (`r = [1, 2];
r.push(r)`) keeps the existing literal cock, which widens on the push evidence
alone; and an aliased value (`r = other; r.push(r)`) keeps the old path by
design (the copy `sp_boxed_arr` makes would break the alias).
