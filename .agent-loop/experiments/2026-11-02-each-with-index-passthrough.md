# `each_with_index` through the enum passthrough (6 REFUSED→PASS)

Date: 2026-11-02 (iteration 482). Frontier: the corrected sole-obstacle histogram
(iteration 481), bucket "a compiler-synthesized helper call" — unnormalized, the
largest single helper name is `__enum_each_with_index__`, carried by 46 of the 65
programs in that bucket.

## Why `each_with_index` is a synthesized helper at all

`each_with_index` is one of the names the analyzer serves through its Ruby-level
`Enumerable` fallback: each call site gets a cloned `__enum_each_with_index__<k>`
and the call is rewritten onto it. The Crystal backend answers those helper calls
through `cr_enum_passthrough`, which maps a synthesized name back to the Crystal
stdlib method whose semantics are verified identical; `each_with_index` was not
in the table, so **even `[1, 2].each_with_index { |x, i| ... }` on a plain Array
was refused**.

## The mapping and the two gates

`cr_enum_passthrough` now answers `each_with_index` for an **Array or Range**
receiver only:

- Crystal's `Array#each_with_index` yields `(element, index)`, exactly Ruby's —
  but a Hash yields Ruby's `[k, v]` Array where Crystal yields a Tuple, and a
  widened receiver could be one, so a Hash (or unknown) receiver keeps the named
  refusal.
- The blockless form is refused at the call site: Ruby answers an Enumerator,
  Crystal an Iterator.

A third difference was measured while testing: Ruby's `each_with_index` answers
its RECEIVER (like `each`), Crystal's answers nil, so a value-position use now
evaluates the receiver once into a temp and answers it
(`(__spkf0 = recv; __spkf0.each_with_index { }; __spkf0)`). Without that,
`p a.each_with_index { }` printed `nil` — measured on
`test_each_return_value` and `test_valued_break_recv`.

## Measurement

Manifest delta is exactly 12 programs, all REFUSED at the baseline. Targeted run:

```
PASS        test_bundle_int_array
PASS        test_each_return_value
PASS        test_enum_own_arm_typed_receiver
PASS        test_issue_3190
PASS        test_issue_3227_iteration_var
PASS        test_zip_typed_recv_poly_arg
DIFF        test_hash_nil_key_local_copy      (runtime IndexError: a nil-keyed
                                                store past the end)
DIFF        test_nested_table_iter            (output truncated after the
                                                nested iteration)
DIFF        test_valued_break_recv            (the block's CONDITIONAL break
                                                path: Crystal's each answers nil
                                                where Ruby answers the receiver)
BUILDFAIL   test_frozen_nul_literal_cache
BUILDFAIL   test_issue_3172
BUILDFAIL   test_object_array_walk_param
```

6 PASS, 3 REFUSED→DIFF (inventory rows OWED to the next adoption, following the
iteration-326/327 precedent: the rows cannot be added while
`test/crystal_corpus_baseline.txt` still records these programs as REFUSED), and
3 REFUSED→BUILDFAIL exposures.

`test_valued_break_recv` also proves the remaining value-model gap: Ruby's
self-returning iterators answer the receiver on the no-break path and the break
value on the break path, and the emitter's `cr_emit_self_return_wrap` declines
the whole call when the block contains any `break`. Closing it needs a `hit` flag
injected at every break site (`(t = recv; hit = false; r = t.each { ... }; hit ?
r : t)`); recorded as the next item in that family, not attempted here.

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD:
**PASS 1,426, DIFF 91 (2 fixable), BUILDFAIL 317, REFUSED 7,323**.
