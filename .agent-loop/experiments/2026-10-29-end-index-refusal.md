# 2026-10-29 — `end[...]`: the index-on-a-block-call trap becomes a named refusal (4 BUILDFAIL→REFUSED)

## The shape

`test_bundle_hash`, `test_issue_3235`, `test_string_range_walk_upto` (and
`test_block_local_widens_map_result`) emit an index read on a `do … end` block
call:

```crystal
h1.transform_keys() do |k| k end["alpha"]?
```

Crystal cannot parse `end[`, so the whole file is a build error. The docs
already record that *parenthesizing* parses but was measured to BUILD programs
that then diverge (Float#round's sign in `test_issue_3235`, and
`test_string_range_walk_upto` hangs), so the honest answer is a named refusal.

## Why the earlier attempt was reverted

Iteration 219 put the refusal at the top of `cr_emit_index_call`, keyed on
`cr_node_is_blockcall(recv)`. That predicate matched **56 emitted programs,
four of them baselined PASS**, because `cr_emit_index_call` is also the entry
point of the poly-slice, `at`, `slice` and string-index paths, which do not
emit brackets (their receivers are never spelled `end[`). Reverted.

## The fix

The refusal now sits at the one place that writes the bracket —
immediately before `cr_emit_recv(...)` + `"["` in the generic index read — so it
fires exactly where the invalid text would be produced.

## Measured

Manifest delta: exactly **4 NOW-REFUSED**, no CHANGED, no NEW-EMIT:

- `test_bundle_hash`, `test_issue_3235`, `test_string_range_walk_upto`
  (BUILDFAIL → REFUSED) and `test_block_local_widens_map_result`
  (BUILDFAIL → REFUSED).
- No baselined PASS program changes; re-ran the three trap programs and they
  report REFUSED.

Expected adopted-relative: **PASS 1,099**, DIFF 69, BUILDFAIL 345, REFUSED
6,424.
