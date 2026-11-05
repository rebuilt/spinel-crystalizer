# `Hash#flatten` as the pairs array with chained flatten (implemented, measured, REVERTED)

Date: 2026-11-05 (iteration 688) — no source change.

## Implemented

Ruby's `Hash#flatten(depth = 1)` answers its `[key, value]` pairs flattened:
the pairs array at depth 0, one level down at the default depth, deeper for a
larger depth. Crystal's `Hash#to_a` yields Tuples (which `Array#flatten` does not
descend into) and its `flatten` takes NO depth argument (probed), so the emission
was `(h).to_a.map { |kv| [kv[0], kv[1]] }.flatten` repeated `depth` times (a
literal depth only). The probe matched CRuby for depth 0, 1 and 2.

## Measured

Manifest delta: **exactly 1 program** — `test_hash_flatten_depth`, which went
**REFUSED→BUILDFAIL**: its `h.flatten(-1)` (Ruby's "flatten completely") has no
bounded Crystal spelling, fell through to the raw call and failed. The other
`Hash#flatten`-refusing programs never reach the arm (their first obstacle is
earlier), so the change had **no gain** and one exposure. Reverted; the tree is
at HEAD.

## Conclusion

`Hash#flatten` is corpus-neutral today: the only program that reaches it needs
the unbounded (negative) depth, which Crystal cannot express by chaining. A
future attempt should either refuse the negative depth explicitly (leaving that
program REFUSED, as now) or model it with a small recursive helper.

## State

Tree at HEAD (`1015f1693`), gate green (manifest PASS, inventory PASS at 32
rows). Counts unchanged: **PASS 1,591 / DIFF 32 / BUILDFAIL 273 / REFUSED 7,261**.
