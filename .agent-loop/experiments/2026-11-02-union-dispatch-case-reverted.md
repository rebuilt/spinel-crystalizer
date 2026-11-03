# 2026-11-02 — a call-site `case` for `map`/`each` on a union: measured and REVERTED

Iteration 512. Second attempt at the union-receiver `map`/`each` exposure, this
time with the shape iteration 511 concluded was needed: a per-kind call-site
`case` with the block call inside each arm (Crystal's `&block` restriction cannot
express a generic catch-all).

## What was built

    (case __spi0 = <recv>
     when Array then __spi0.map do |x| … end
     when Range then __spi0.to_a.map do |x| … end
     else raise NoMethodError.new("undefined method 'map' for #{…}")
     end)

Probed first in isolation: Crystal's `case x; when Array` DOES narrow a union
member and the Array arm compiles and runs.

## Why it was reverted

Over the same 29-program affected set the run gave **11 BUILDFAIL, 9 DIFF and 9
PASS** — and the DIFFs are the point: a union that contains a **Hash** (or any
other container Ruby can iterate) now lands in the `else` arm and raises, where
the previous spelling worked. The emitter does not know the union's MEMBERS, so
it cannot emit an arm for each of them; a blanket Array/Range case is wrong for
every other member. Iteration 511's helper form failed differently (Crystal
cannot type a catch-all block, and the wide gate moved 29 programs with a PASS
regression).

## Conclusion (for BLOCKERS)

Both spellings fail for the same root cause: the EMITTED UNION's members are not
available at the call site. The unblock is to carry the emitted member list (the
same information `cr_value_emitted_union` reduces to a boolean) and emit one
`case` arm per member, with the kind-specific iterator spelling for each — an
emitter-side fact that does not exist yet.

## Result

Reverted; tree at HEAD, manifest check green (1873 emitted / 7286 refused).
Counts unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**,
REFUSED **7,285**.
