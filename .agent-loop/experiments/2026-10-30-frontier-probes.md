# Three probes on the post-327 frontier; none yields a PASS (iteration 328)

The frontier after iteration 327 named the generic-inference cluster
(`can't infer the type parameter K for the generic class Hash(…)`, 3–4
programs) and the nilable/boxed leftovers of the combinatorics sweep. All three
probes below were measured and reverted: each fixes its own bug, but the
program behind it then stops on a PARKED rung, so the metric does not move.

## 1. `Hash.new { |h, k| … }` with a default block

Crystal cannot infer `K`/`V` from a block-only `Hash.new`; the emitter ships
`Hash.new() do |h, k| … end`. An arm that spells the analyzer's hash type on the
constructor fires for `test_hash_new_block_key_type` (1 of its calls) and for
none of the other three programs in the cluster (`TY_SYM_POLY_HASH` /
`TY_STR_POLY_HASH` map to nothing in `cr_map_type`). The program still does not
build (its other `Hash.new` is poly). Spelling the poly case as
`Hash(SpValue, SpValue)` builds the constructor but then breaks every read:
`sp_shovel_any(words["a"], 1)` — `expected argument #1 … to be Array(SpValue)
or Array(T), not SpValue` — because a boxed hash needs `words[sp_box("a")]`.
That is the poly-hash key model, the same seam recorded at iteration 274
("the bucket is four seams, not one pin") and parked in `BLOCKERS.md`.

## 2. A value-position ivar write into a poly ivar did not box

`def each = (@got = yield)` emits `((@got = yield))` into a declared
`@got : SpValue?`; the STATEMENT arm boxes a poly-ivar write but the
value-position arm (iteration 306) did not, so `Array(Float64)` was assigned to
`SpValue?` and the build failed. Applying the statement arm's rule
(`cr_emit_boxed` when `cr_is_poly(cr_ivar_type(...))`) emits
`((@got = sp_box(yield)))` and the program then stops on the next gap —
`bx.got().not_nil!.permutations(…)`: a call on a BOXED value needs the
boxed-value dispatch seam (`sp_send_any`), which is parked. Manifest delta is
exactly that one program, BUILDFAIL→BUILDFAIL. No PASS, so reverted (a
correctness fix with no metric movement is not a step).

## 3. A combinatorics block answers the receiver in Ruby, nil in Crystal

`def all = @rows.repeated_combination(1) { |q| q }` answers the receiver in
Ruby, while the emitted `.each` answers nil, so `c = all; c[c.size + 1] = 9`
fails to build. A `tap` wrap would fix the value, but the program then hits the
parked nil-extension rung (a write past the end pads nil in Ruby and raises
IndexError in Crystal — the same rung that made
`test_array_nil_bit_after_shift_and_backtrack` a DIFF at iteration 327). No
PASS, so not implemented.

## Frontier re-survey (`crystal_obstacle_survey.sh`, 2,107 sole-obstacle programs)

| only | first obstacle | status |
|---|---|---|
| 883 | `method 'X' is not in the Crystal subset` | the long tail; each name is its own rung |
| 738 | a poly/unknown ivar | measured dead at 169–170 (needs container-wide widening) |
| 594 | a side-effecting statement in a class/module body | needs the two-pass emission to run in order |
| 475 | keyword/rest parameters | unmodelled |
| 272 | a yielding method beside a poly-receiver call | parked poly dispatch |
| 152 | a class named like a stdlib generic | `Box`/`Value` are mangled; the rest need per-name analysis (`Time`, `Regex`, `Exception` are used by the runtime itself) |
| 148 | `Object` has no such method | long tail |
| 140 | lambda/proc | needs a Proc value model |

Conclusion: every bucket large enough to be a rung is parked. The productive
work is the long tail, one or two programs per step, and the parked rungs
(nil-extension, poly-hash keys, boxed dispatch, poly ivars) are what block the
programs those steps un-refuse.
