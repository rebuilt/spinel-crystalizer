# 2026-10-29 — `nil.to_h`/`nil.to_a` (+1 PASS); two rungs measured and reverted

## Landed: `NilClass#to_h` / `#to_a`

Ruby's `nil.to_h` answers `{}` and `nil.to_a` answers `[]`; Crystal's `Nil` has
neither, so `nil.to_h == {}` (bundle/test shapes) was a build error. The arm
emits the backend's *boxed* empty container (`Hash(SpValue, SpValue).new` /
`Array(SpValue).new`) — the same spelling an untyped bare `{}`/`[]` gets — which
prints, compares, `.length`/`.empty?` and iterates like Ruby's empty container.

Measured over the 9 corpus programs using `nil.to_h`/`nil.to_a`:
**+1 PASS** (`test_issue_3040`), 0 lost, 0 new DIFF/BUILDFAIL. Manifest: one
CHANGED program. The rest of the 9 stop earlier (`nil.to_a(1)` is an arity
error, others refuse before this line).

## Measured and reverted: `include Comparable` → `include Comparable(T)`

The largest first-obstacle statement in a class body is `include` (455
programs' first refused line; the modules are `Enumerable` 42, `Comparable` 39
in the sampled set). Emitting Crystal's comparable mixin for a class that
defines `<=>` (`include Comparable(<Class>)`) gave **+6 PASS** on the 58
`include Comparable` programs — but also **3 REFUSED→DIFF** and 2 BUILDFAIL,
so it is not landable:

- Crystal's `Comparable(T)#==`/`#<=>` take exactly `T`; Ruby's Comparable
  compares against ANY object and treats a nil `<=>` as a failed comparison
  (`test_poly_eq_nil_user_eq` compares against `nil`; `test_comparable_nil_spaceship`
  expects `ArgumentError: comparison of Bad with Bad failed`).
- a mixed-class array (`[Rectangle, Square].sort`) is fine in Ruby (both answer
  `area`) but Crystal's typed `<=>` rejects Square vs Rectangle
  (`test_issue_3188`), which is what the backend's own `sp_cmp_any` exists for.

The 6 PASSes are real, but the 3 divergences are structural (dynamic vs typed
comparison), not a gate that a receiver check can close. Recorded; the backend
keeps the refusal. `Enumerable` cannot be emitted at all: Crystal's
`Enumerable(T)` needs the element type, which the class body does not know.

## Measured and reverted: `Array#delete(obj) { |v| }` must yield `obj`

`sp_arr_delete` ends `found ? last : yield` — with no argument, while Ruby's
`Array#delete(obj) { |v| }` yields the object. Passing `obj` (`yield obj`) is
the correct fix, but the only program it unblocks
(`test_array_delete_block_float_past_int`) then crashes on `c[3] = 7` — the
array-gap nil-extension family — turning BUILDFAIL into a DIFF with no PASS.
Reverted; the one-line fix is ready for the rung that lands array gaps.
