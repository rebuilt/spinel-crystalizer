# 2026-10-25 — `Integer#times` in value position

- Date: 2026-10-25 (iteration 2)
- Corpus keys / files: `test_integer_times_as_expr` (DIFF), plus the three
  programs whose emission changed: `test_inline_call_value_receiver` (PASS),
  `test_inline_yield_value_type_result` (PASS), `test_gc_alloc_front_sizes`
  (BUILDFAIL).
- Hypothesis: `cr_emit_self_return_wrap` already wraps a self-returning
  iterator in `recv.tap { |r| r.m { blk } }` in value position, but its Integer
  receiver arm (`int_iter`) lists only `upto` and `downto`. `times` is missing,
  so `x = 5.times { }` emitted Crystal's `5.times { }`, which answers nil.
  Ruby answers the receiver (5). Adding `times` to that arm should fix the test
  and is the whole change.
- Cheapest discriminating test: emit/build/compare
  `test/integer_times_as_expr.rb`, then a 32-file `integer*`/`times*`/
  `upto*`/`downto*`/`issue_2877` subset through `crystal_corpus.sh`.

## Before

```
x = 5_i64.times() do
  nil
end
puts(x)          # prints an empty line; Ruby prints 5
```

(`upto`/`downto` in the same file were already wrapped and correct.)

## Command

```sh
# one-condition change in src/codegen_crystal.c, cr_emit_self_return_wrap:
#   int int_iter = (rt == TY_INT || rt == TY_BIGINT) &&
#                  (downto || upto || times);
make -j"$(nproc)" bin/spinel
bash scripts/crystal_corpus.sh /tmp/subset2.txt /tmp/subset2 8
```

## Result

```
PASS 4   DIFF 1   BUILDFAIL 1   REFUSED 26        (32 programs)
```

- `test_integer_times_as_expr` DIFF → **PASS**
- `test_integer_literal_no_int32_overflow`, `test_integer_step_no_limit`,
  `test_upto_downto_block` stay PASS
- `test_times_chain_boxed_receiver` stays DIFF, `test_issue_2877` stays
  REFUSED, `test_times_upto_boxed_nil_recv` stays REFUSED: no baseline PASS
  moved.

Emission manifest diff: exactly four programs, all genuine value-position
`times` sites:

- `test_integer_times_as_expr` — the target;
- `test_inline_call_value_receiver` — `CHURN.times { }` is `churn`'s return
  value (stays PASS);
- `test_inline_yield_value_type_result` — `timed() { 10.times { |i| i } }`
  (stays PASS);
- `test_gc_alloc_front_sizes` — a `3000.times` whose value feeds the loop
  (stays BUILDFAIL for its unrelated GC/sparse-object causes).

A 4-program re-run of those emission-changed files: 3 PASS, 1 BUILDFAIL
(`test_gc_alloc_front_sizes`, unchanged from baseline), no regression.

## Conclusion: keep

One condition, no new helper, no runtime change, and the wrap is the same
`tap` spelling already used for `each`/`upto`/`downto`. `times` was an
oversight in the Integer arm, not a deliberate exclusion: the receiver is
emitted verbatim, so `tap` answers exactly the Integer Ruby answers.

## Follow-up

`test_times_chain_boxed_receiver` remains a DIFF for a different cause (a boxed
receiver's chain value), not this arm.
