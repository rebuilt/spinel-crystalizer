# A blockless Integer-iterator `map` was left lazy

Iteration 615 (2026-11-04), M3 item: the DIFF row
`test_times_chain_boxed_receiver` (family `enumerator-values`).

## Hypothesis

Ruby's `Enumerator#map`/`#collect` is EAGER (it answers an Array); Crystal's
`Iterator#map` is lazy and answers a `MapIterator`, which `p` renders as the
iterator object. A blockless Integer-iterator chain (`n.times`, `a.upto(b)`,
`b.downto(a)`, and the same through `.each`/`.with_index`) is exactly such a
lazy Crystal source, so its `map` must materialize with `.to_a`.

## Commands and probes

```
bin/spinel --target crystal test/times_chain_boxed_receiver.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/times_chain_boxed_receiver.rb > ref.out; diff -u ref.out got.out
```

The only differing lines were the two `map` results:

```
[[2, 3, 4, 5], [10, 8, 6, 4], 1]   vs  [[...], Iterator::MapIterator(...), 1]
[0, 2, 4]                          vs  Iterator::MapIterator(...)
```

Direct Crystal probe of the shape:

```
p 3.times.map { |k| k }        # Iterator::MapIterator(...)
p 3.times.map { |k| k }.to_a   # [0, 1, 2]
p 5.downto(2).map { |i| i*2 }.to_a  # [10, 8, 6, 4]
```

## Change

`cr_chain_over_int_iter()` recognises a blockless `times`/`upto`/`downto` call
(concrete Integer receiver) under the pairing links `each`, `with_index` and
`each_with_index`. A `map`/`collect` with a block over such a chain emits the
map and then `.to_a`, matching Ruby's eager answer. The arm is placed beside
the existing blockless-`with_index` materialization, so no other consumer's
spelling changes.

## Result

Manifest delta is 4 programs, all HASH-only (no status flips). The targeted
4-program corpus run:

- `test_times_chain_boxed_receiver` **DIFF→PASS**
- `test_each_cons_with_index_map_no_double_gets` **BUILDFAIL→PASS**
- `test_struct_member_size_reader` **BUILDFAIL→PASS**
- `test_int_step_blockless_enumerator` stays BUILDFAIL (a `step` seam, not this
  arm)

0 regressions; expected at HEAD **PASS 1,532 / DIFF 44 / BUILDFAIL 305**.
`test_times_chain_boxed_receiver`'s inventory row stays until the next full-run
adoption removes it.
