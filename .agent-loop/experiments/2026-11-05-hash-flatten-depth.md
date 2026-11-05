# `Hash#flatten(depth)` via a literal number of one-level spreads (landed, +1 PASS)

Date: 2026-11-05 (iteration 700).

## Frontier item

STATE item (10): `Hash#flatten`'s negative depth (measured at iteration 688 and
reverted). Ruby's `Hash#flatten(depth = 1)` IS `to_a.flatten(depth)`:
- `0` keeps the `[key, value]` pairs (`[[:a, 1], [:b, 2]]`);
- `1` (the default) interleaves them (`[:a, 1, :b, 2]`);
- a deeper count expands Array VALUES one level per count;
- a negative count flattens completely.

Crystal's Hash has no `flatten` and its `Array#flatten` takes no depth argument
(probed: `Array#flatten (given 1, expected 0)`).

## Implemented

In `cr_emit_call_special`, for a Hash receiver, blockless, 0 or 1 argument:

```crystal
(recv.to_a.map { |__spkv| [__spkv[0], __spkv[1]] })   # Ruby's [k, v] Arrays
  .flat_map { |__spfe| __spfe.is_a?(Array) ? __spfe : [__spfe] }   # one per depth level
```

A literal depth emits exactly that many `flat_map` rounds (0 rounds = the pairs
array); a negative depth uses Crystal's full `.flatten` (identical to Ruby's
"flatten completely"). A non-literal depth is REFUSED by name, since the round
count must be static.

`flat_map` was probed on a union that includes an Array member
(`[1, [2, 3]] of Int32 | Array(Int32)`) and on the nested pairs array; both
flatten one level with the right element union, so no boxed carrier is needed.

## Result

`test_hash_flatten_depth` REFUSED→**PASS**, byte-identical to CRuby (all seven
`p` lines). Manifest delta: exactly ONE program (`NEW-EMIT`), no new DIFF.
A dynamic-depth probe refuses with a named reason.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
