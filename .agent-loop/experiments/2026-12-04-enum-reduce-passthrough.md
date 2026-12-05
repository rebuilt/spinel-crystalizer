# n263 — `reduce` with a block through `cr_enum_passthrough`

## Hypothesis

`cr_enum_passthrough` maps `__enum_inject__` to Crystal's `reduce` but not
`__enum_reduce__`, so the analyzer's desugared block form
(`orders.reduce(&:plus)` -> `__enum_reduce__N(orders) { … }`) falls through to
the named refusal at the synthesized helper call. Crystal's `reduce` answers the
same fold for an Array/Range receiver, so mapping the name should be a gain for
every corpus program that reaches it.

## Command

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/symbol_reduce_user_method.rb -S
# before: unsupported=1 at line 45, `__enum_reduce__1`
# after:  unsupported=0, builds, stdout byte-identical to CRuby
```

## Change

- `cr_enum_passthrough` gains `CR_ENUM_IS("reduce")`, gated to
  `ty_is_array`/`ty_is_obj_array`/`TY_RANGE`. A Hash receiver folds pair Tuples
  in Crystal where Ruby folds `[k, v]` Arrays, and a widened receiver could be
  one, so both keep the refusal — the same rule `drop_while`, `partition`,
  `find` and `each_with_index` already follow.
- The call site refuses a BLOCKLESS `reduce` by name (`reduce_noblock`, gated on
  the `__enum_reduce__` prefix so a blockless `inject` keeps its old path):
  Ruby raises LocalJumpError, and Crystal's `reduce` has no blockless form at
  all.
- Unchanged: the `sym_op` ARGUMENT refusal (`reduce(:+)` keeps the dedicated
  typed-fold arm), the `sym_block` arm (`&:op`), and `__enum_inject__`.

## Manifest delta (exactly these 5 programs, all previously REFUSED)

| program | before | after |
|---|---|---|
| `test_symbol_reduce_user_method` | REFUSED | **PASS** |
| `test_enum_index_reduce` | REFUSED | **PASS** |
| `test_reduce_array_set_ops` | REFUSED | **PASS** |
| `test_fold_literal_table_empty_row` | REFUSED | BUILDFAIL (exposure) |
| `test_reduce_no_init_hash_merge` | REFUSED | DIFF (exposure) |

(`test_poly_reduce_operator_symbol` and
`test_block_return_in_spliced_iterator_slot` also show REFUSED->PASS in the
subset, but those are n261's and n262's already-emitted gains against the older
adopted baseline; they are not in this manifest delta.)

## Measured subset

`test/*.rb` + `test/*/*.rb` naming `.reduce`/`.inject` OR `.find`/`.detect`
(302 programs, 8 jobs):

```
BUILDFAIL 5   DIFF 3   PASS 55   REFUSED 239
```

Transitions against the baseline: five REFUSED->PASS, one REFUSED->BUILDFAIL,
one REFUSED->DIFF, **zero PASS regressions**. Canaries all hold:
`test_inject_symbol_root`, `test_reduce_seed_kinds`,
`test_poly_reduce_operator_symbol`, `test_each_with_object_empty_seed`, and the
n262 `.find`/`.detect` family (`test_block_return_in_spliced_iterator_slot`
still PASS).

## The two exposures

- `test_reduce_no_init_hash_merge` (REFUSED->DIFF): its last fold
  `[[1], [2], [3]].reduce { |x, y| x + y }` types the block parameters POLY, so
  `+` goes through `sp_add_any`, whose arm set has no Array concatenation
  (`no implicit conversion of Array into Array`). Unrelated pre-existing gap;
  an `Array(T)` arm on the gated `sp_add_any` block (or native `+` for a
  concrete nested-array element) is the unblock. Inventory row OWED at the next
  adoption.
- `test_fold_literal_table_empty_row` (REFUSED->BUILDFAIL): stops on a boxed
  mboxed accumulation typed `(Array(Int64) | Array(SpValue))` — the parked
  boxed-container model.

Narrowing was measured and rejected: the receiver types are identical
(`TY_POLY_ARRAY`) across the gains and the DIFF, so no static gate separates
them (`ty_is_obj_array` would also refuse the target
`test_symbol_reduce_user_method`, whose `orders` local is a `TY_POLY_ARRAY`).

## Result

Gate green (agree=177), inventory clean (the two exposure rows are owed at the
next adoption because the baseline still says REFUSED for both). Expected HEAD
counts, from n262's 2,669/38/2/138/6,312 plus this turn's three gains and two
exposures: **2,672 PASS / DIFF 39 / EXITDIFF 2 / BUILDFAIL 139 / REFUSED
6,308**.
