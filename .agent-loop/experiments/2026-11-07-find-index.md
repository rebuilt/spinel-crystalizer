# Enumerable#find_index: Array -> index, Hash pairs materialized (2 PASS)

## Hypothesis

`find_index(obj)` is Ruby's `Enumerable#find_index`: it compares `==` against
each element and answers nil on a miss. Crystal's Array spells it `index`
(the same comparison), but Crystal's `Hash#find_index` compares the yielded
Tuple against the pair Array and always misses; Ruby's Hash yields `[k, v]`
Arrays.

## Experiment

Emitted `test/find_index_miss_nil_local.rb`: every call was
`undefined method 'find_index' for Array(...)`. Hand-patching the Array calls
to `.index(...)` and the Hash calls to
`.map { |k, v| [k, v] }.index(...)` built and answered byte-identically to
CRuby (mixed-array miss, `nil` element match, both hash pair lookups, and the
stored-local misses).

## Change

- `cr_translate_name` maps `find_index` to `index` for an Array/object-Array
  receiver (name kept for a user method of the same name).
- `cr_emit_call_special` emits a Hash receiver's one-argument `find_index` as
  `(recv).map { |__spfi_k, __spfi_v| [__spfi_k, __spfi_v] }.index(arg)`.

## Measurement

Manifest delta 4 programs, all re-run through the corpus harness:
`test_find_index_miss_nil_local` BUILDFAIL->**PASS** and
`test_more_truthies_nil_compare` REFUSED->**PASS**; two recorded
REFUSED->BUILDFAIL exposures at their next seams
(`test_find_index_miss_own_def`, `test_array_index_blockless_enum`; the latter
reaches the blockless-enumerator rung). 0 PASS regressions, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

Two PASS gains. HEAD: PASS **1,716** / BUILDFAIL **215** / REFUSED **7,194**.
