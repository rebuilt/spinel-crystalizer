# 2026-11-02 — `Array#insert` named for its real blocker; two items parked

Iteration 508. The frontier's cheap rungs are exhausted, so the turn probed three
candidates, refined one refusal, and parked the two that need a representation
rung.

## Landed: the `Array#insert` refusal names the real blocker

`insert` was refused as "not in the Crystal subset", which hides WHY. Ruby's
`Array#insert(index, *objs)` GROWS the array — an index past the end pads with
nils (`[1,2].insert(5, 9)` is `[1, 2, nil, nil, nil, 9]`) and a negative index
counts from the end + 1 (`insert(-1, x)` appends) — while Crystal's own `insert`
takes one value and reads a negative index differently, and a concrete
`Array(T)` cannot hold the padding. The refusal now says exactly that (message
only: the emitted set is unchanged, so the manifest check is identical).

## Measured and parked

- **Array#insert emission**: blocked on the same nil-extension rung (see above),
  so it cannot land before that representation exists.
- **multi-assign INDEX targets** (`r[0], r[1] = ...`, three `require`/`load` word
  tests): iterations 503–504 measured that the store must grow at
  `index == size` and pad past it, and that a static-length simulation cannot
  even fire because the ANALYZER/desugarer lowers the masgn's own index stores
  into `[]=` CALL nodes BESIDE the MultiWriteNode (siblings). Parked in
  BLOCKERS.md with the cheapest unblock experiment (dump one program's statement
  list around the masgn; an analyzer question, so `make test`).
- **a `map` whose block MUTATES the receiver** (`test_obj_array_map_element_root`,
  a DIFF): the emitted Crystal SEGFAULTS (invalid memory access) because Ruby's
  `map` re-reads the array's length each step (after `clear` it stops with one
  element) while Crystal's captures the size up front. Parked in BLOCKERS.md with
  the index-driven walk experiment; this is a crash worth fixing, but not inside
  one turn's budget.
- `String#insert` on a mutable String already works (probed); the two programs in
  that bucket use an IMMUTABLE String receiver, which is the mutability rung.

## Result

No emitted code changed; the manifest check passes with the same counts. Gate
green (`JOBS=12`). Counts unchanged: **PASS 1,454**, DIFF **89** (1 row owed),
BUILDFAIL **315**, REFUSED **7,299**.
