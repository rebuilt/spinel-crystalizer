# min/max with a comparator block (iteration 272)

## Question

`test_sort_min_max_block_comparator` (sort-comparator DIFF) prints `1` where
CRuby prints `5` for `[3,1,4,1,5].min { |a,b| b <=> a }`. The emitted code was
`sp_arr_min([3, 1, 4, 1, 5])` -- the comparator block was silently DROPPED.

## Probe

```sh
bin/spinel --target crystal test/sort_min_max_block_comparator.rb -S | grep min
#   puts((sp_arr_min([3_i64, 1_i64, 4_i64, 1_i64, 5_i64])))
```

The pop/shift/first/last/min/max arm claimed every no-argument array call
without checking `block`, so a comparator form took the blockless helper. Crystal
itself takes no block on `min`/`max` (`Array(Int32)#min is not expected to be
invoked with a block`), so the block must be folded, not passed through.

## Fix

The arm now claims min/max only without a block; a comparator form emits
`sp_min_cmp(recv) { |a, b| ... }` / `sp_max_cmp(...)`, which fold with Ruby's
comparator (`yield(x, m) < 0` for min, `> 0` for max) and answer the boxed
element (nil on empty), the same shape `sp_arr_min/max` already do.

## Measurement

Manifest delta is 3 programs: `test_sort_min_max_block_comparator` DIFF→PASS,
`test_comparator_block_arity` and `test_sort_block_nil_compare` still BUILDFAIL
(their first error is elsewhere). A targeted run over exactly those confirms.

Expected at HEAD: **PASS 1,144**, DIFF 57, BUILDFAIL 313, REFUSED 6,423.
