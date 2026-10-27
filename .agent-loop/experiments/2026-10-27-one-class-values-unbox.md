# 2026-10-27 — one-class hash value reads: +1 PASS, 0 regressions

Follow-up to `2026-10-27-poly-hash-values.md`, applying its recommended narrower
rule ("hash rows only when the hash's value type is a concrete class").

## Hypothesis

The reverted attempt's regression came from using the HASH yield row for every
pinned hash. For a poly-valued hash the block binding must stay an `SpValue`
(its methods dispatch through `sp_box_send`). Restricting the hash row to a block
whose value parameter is a CONCRETE user class keeps the one-class unbox and
leaves the poly-poly path exactly as it was.

## Commands

```sh
bin/spinel --target crystal test/hash_one_class_values.rb -S > b.cr
crystal build --release -o b.bin b.cr && ./b.bin | diff -u <(ruby test/hash_one_class_values.rb) -
bash scripts/crystal_emission_manifest.sh generate
bash scripts/crystal_agent_gate.sh
bash scripts/crystal_corpus.sh /tmp/exp/oneclass/subset.txt /tmp/exp/oneclass/run 2
```

Before the change the first error was `undefined method 'n' for SpValue` at the
`x.not_nil!.n()` line; after it the program builds and prints byte-identical
output.

## Result

- `test_hash_one_class_values`: BUILDFAIL → PASS.
- `test_hash_each_key_value`, `test_poly_poly_hash_each_value`: PASS → PASS
  (the two regressions of the blanket attempt do not recur).
- `test_hash_one_class_values_bounds`: BUILDFAIL → BUILDFAIL (first error still
  `undefined method 'n' for SpValue`, in the mixed-class case where the values
  stay boxed; needs the dynamic-dispatch rung).
- Manifest diff: exactly those two programs. Gate green.

## Notes

- Part 1 (`spvalue_locals`) is inert outside the two programs: the manifest
  changed nowhere else, so the "single write + emitted SpValue + analyzer object
  type" fact never fires elsewhere in the corpus today.
- The bounds program is the boundary of this rung, not a bug: a boxed value's
  `x.n` is a dispatch question, not an unboxing one.
