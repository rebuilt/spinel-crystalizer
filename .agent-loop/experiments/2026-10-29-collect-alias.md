# 2026-10-29 — `collect`/`collect!` are `map`/`map!` (+3 PASS)

## Selection

Rebuilt the per-name sole-obstacle histogram after iteration 208 (the official
survey collapses every method name to `'X'`, so the raw reason lines were
deduplicated). The array aliases were the cheapest remaining group: `collect` 4,
`collect!` 3, `filter` 1. `collect` turned out to be cheaper than expected: the
emitted prelude ALREADY reopens `class Array(T)` with

```crystal
def collect(&block : T -> U) : Array(U) forall U
  map { |x| yield x }
end
```

for the window-chain path, so an Array receiver needs no translation and no
preamble change at all.

## Shape

- `cr_builtin_ok` now lists `collect`/`collect!` (the old comment calling them
  "absent from Crystal" was stale for an Array receiver — the shim above).
- `cr_translate_name` maps `collect!` → `map!` for an Array-family receiver that
  does not define its own (same method: an in-place transform answering the
  array). `collect` itself is left alone: the shim is the exact `map`.
- `cr_missing_method` keeps two refusals so the new allowlist cannot ship a
  build error:
  - a BLOCKLESS `collect`/`collect!` — Ruby answers a labelled Enumerator
    (`#<Enumerator: [1, 2]:collect>`), which Crystal's Iterator does not
    reproduce;
  - `collect` on a Hash — Ruby yields `[key, value]` Arrays and answers an
    Array, while Crystal has no Hash#collect at all.

The first probe (allowlist + translation, no refusals) measured 3 PASS but 3
REFUSED→BUILDFAIL: the blockless cases (`enum_label_alias_and_hash_walks`,
`map_bang_with_index`) and `map_bang_nil_elem`. After the blockless refusal only
the last remains.

## Measurement

Subset: all 42 corpus programs mentioning `.collect`/`.collect!`.

- before (baseline): PASS 5, BUILDFAIL 2, REFUSED 35
- after: PASS 8, BUILDFAIL 3, REFUSED 31

`REFUSED → PASS`: `test_array_map_bang`, `test_block_forward_map`,
`test_reader_shadows_inherited_def`. `REFUSED → BUILDFAIL`:
`test_map_bang_nil_elem` — its `collect!` now translates, and the build stops
further on at `p b.map! { |v| v.nil? ? -1 : v }.sum`, where Crystal's `sum`
refuses an `Array(Int64 | Nil)` ("`Enumerable#sum` does not support Union
types"). That is a separate, pre-existing gap (nilable-element fold), not the
alias. Every baselined-PASS program in the subset still passes (5/5, including
`test_each_slice_cons_enumerator`'s `.to_a.collect` chain and the user-defined
`collect` in `test_inline_nested_yield_ivar_self`).

Manifest: 4 NEW-EMIT (the three PASSes plus `test_map_bang_nil_elem`) and 1
CHANGED (`test_map_bang_widens_element_type`, BUILDFAIL before and after, whose
emitted `collect!` became `map!`) — exactly the affected programs. Gate green.

Expected adopted-relative: **PASS 1,059**, DIFF 71, BUILDFAIL 319, REFUSED
6,492.

## Not done

`filter` (1 program, `Hash#filter` with an Integer block value) was left alone:
the Hash truthiness/wrapping path is keyed on `select`, and renaming would need
that path to see the alias first. `collect` on a Hash, and a blockless collect,
stay refused by name.
