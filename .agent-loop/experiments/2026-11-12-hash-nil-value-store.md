# A nil-storing `[]=` on a first-binding empty hash (`test/issue_3283`)

Iteration 942. Assigned item: the Hash pair block with a
`slice_before`/`slice_after`/`chunk` family call
(`test/hash_chunk_pair_params`). That program was measured and PARKED this turn
(below); the singleton `test/issue_3283` was taken from
`scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261112-075852`.

## Hypothesis

`test/issue_3283`:

```ruby
h = {}
raw = serialized.to_s
h["k"] = if raw == "true"
elsif raw.length >= 2
  raw[1, raw.length - 2].to_s
else
  raw
end
```

The empty hash literal is pinned `Hash(String, String)` from the analyzer's
`TY_STR_HASH` kind, but the stored value is `String | Nil` (the first branch is
an empty `if` body), so Crystal rejects the store:
`expected argument #2 to 'Hash(…)#[]=' to be String, not (…)`.

## Command / result

    bin/spinel --target crystal test/issue_3283.rb -S > prog.cr
    crystal build -o prog.bin prog.cr
    # Error: expected argument #2 to 'Hash(String, String)#[]=' to be String

Hand patch `h = Hash(String, String).new` -> `Hash(String, String?).new`: the
program then builds and prints CRuby's answer byte for byte
(`{"k" => "b"}`, `{"k" => nil}`, `{"k" => "x"}`). Exactly one seam.

## Conclusion / landed

`cr_local_hash_nilval` claims a FIRST-BINDING local: one local write in the
scope, and a `[]=`/`store` on that same local in that scope whose value may be
nil by `cr_value_may_nil_static` (a literal nil, an empty statement body, or an
`if`/`unless` with an empty/nil branch). `cr_empty_hash_literal_nilval` finds
the empty literal from its local write, and the `NK_HashNode` arm spells
`Hash(K, V?).new` instead of `Hash(K, V).new`.

Manifest delta is exactly one program (the target), 0 new DIFF, gate green.
`test/issue_3283` BUILDFAIL→PASS.

## Parked: `test/hash_chunk_pair_params`

Measured at HEAD; it is at least five independent seams, not the single
Tuple-index narrowing the HANDOFF proposed:

1. `slice_before`/`slice_after` with a BLOCK (seven lines): the existing
   `sp_slice_before`/`sp_slice_after` helpers take a PATTERN argument only, so a
   block form is emitted as `h.to_a().slice_before() do …end` — no block slot.
2. `chunk` on a Hash receiver: Crystal's `Enumerable#chunk` answers
   `Tuple(U, Array(Tuple(K,V)))`, Ruby an Enumerable of `[key, members]`
   Arrays, so `.to_a` prints `{true, {...}}` shapes.
3. `kv[1]` on `h.to_a` (a `Tuple(Symbol, Int64)` read through a LITERAL index)
   still types the whole element union `Int64 | Symbol` — the fresh-literal
   narrowing arm does not reach a Tuple-typed value.
4. `[1, [2, 3], 4].slice_before { |a, b| … }`: only an Array element splats, so
   `b` binds nil for the scalars (the auto-splat nil-fill rule).
5. `[[:x,1],[:y,1]].chunk { |k, v, w| … }`: a 3-parameter block over 2-element
   pairs binds `w` nil.

Each is its own rung, and (1) and (2) are new helper families, so the program is
parked by name in BLOCKERS.md.
