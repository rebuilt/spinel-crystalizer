# Hash#sort: the refusal, the desugar hop, and the pair comparator

Item: `Hash#sort` in the hashish arm must take the comparator sort (handoff,
iteration 31 of the 2026-12-05 run).

## Hypothesis

`sp_sort_any(x : Hash)` (Ruby's `[k, v]` pair sort with `sp_cmp_any`) is
already the faithful answer for a hash's `sort`, exactly as iteration 30 used
it for `min`/`max`. Two call shapes reach `sort`:

1. a statically hash-typed receiver (`def f(h) = h.sort`) hits the explicit
   `Hash#sort` refusal that precedes the hashish block;
2. a hash LOCAL is first rewritten by the analyzer's
   `desugar_enumerable_via_to_a` pass into `h.to_a.sort` (the hop is marked
   `made_to_a`), so the poly-array sort arm sees a `to_a` receiver and sorts
   the `{k, v}` Tuples Crystal's `Hash#to_a` yields, comparing them with
   `sp_cmp_any`.

## Commands and results

Minimal reproduction, before the change:

```sh
h = {"b" => 2, "a" => 1}
p h.sort
```

emitted `p(h.to_a().sort { |x, y| -sp_cmp_any(y, x) })`, which BUILT and then
raised at run time:

```
Unhandled exception: comparison of Tuple with Tuple failed (ArgumentError)
```

CRuby prints `[["a", 1], ["b", 2]]`.

The corpus target `test/hash_sort_pairs` refused at HEAD with four
`Hash#sort (Crystal's Hash has no sort; its pairs are Tuples, not Ruby's
Arrays)` reasons (its four receivers are method parameters, shape 1).

A standalone Crystal probe confirmed `x.to_a.map { |kv| [kv[0], kv[1]] }
.sort { |a, b| sp_cmp_any(a, b) }` answers `[["a", 1], ["b", 2]]`,
`[["x", 1]]` and `[]` for the empty hash -- `sp_cmp_any` has an Array arm.

## Change

1. The `Hash#sort` refusal now emits `sp_sort_any(recv)` (sets
   `uses_sort_any`/`uses_cmp_any`).
2. The same route replaces the hashish block's `sort` spelling
   (`(<recv>).to_a.map { [k, v] }.sort`, whose native `Array#sort` cannot order
   a pair union); `min`/`max` already used `sp_sort_any(...).first?/.last?`.
3. The poly-array sort arm learns the desugar hop: a `sort` whose receiver is a
   `made_to_a` `to_a` call over a hash-typed expression emits
   `sp_sort_any(<inner hash>)`.

## Result

`test/hash_sort_pairs` REFUSED -> PASS, byte-identical stdout to CRuby (the
`KeyError`-free stderr warning about the duplicate `10` key is a CRuby warning
and is not compared). The emission manifest delta is exactly that one program
(all 9,159 checked); a 7-program targeted run has the target as the only
status change (0 PASS regressions, 0 new DIFF). Canaries `test_issue_2935`
(PASS) and `test_time_min_poly_slot` (iteration 30's gain, PASS) hold.
