# 2026-10-27 — the sum family's block members: +3 PASS, 0 regressions

Follow-up to `2026-10-27-hash-sum.md`. The block form of `sum` dies in Crystal
because `Enumerable#sum` starts from `T.zero` and a block result of
nil/true/false/Symbol/String has no `zero`.

## Change

- `sp_add_any(x : SpValue, y : SpValue) : SpValue`: Ruby's `+` over boxed
  values (Int/Float promotion, String concatenation, TypeError otherwise) plus
  `sp_coerce_name` for Ruby's `true`/`nil`/`:sym`/class wording.
- `sp_sum_boxed(xs)` / `sp_sum_seed_boxed(xs, init)` (blockless, for a pinned
  `Array(SpValue)` and for String-array sums) and `sp_sum_block(xs) { }` (block
  form), all folding from `sp_box(0)` through the boxed add.

## Measured narrowing (three regressions caught by the changed-program run)

The first cut folded every array receiver; the 48-program manifest sweep found:

| program | before → after | cause | narrowing |
|---|---|---|---|
| `test_array_sum_concat_init` | PASS → DIFF | an Array seed CONCATENATES pairs in Ruby; the boxed add raises | only a scalar/absent seed is folded |
| `test_array_sum_user_block` | PASS → BUILDFAIL | `sum(SumVector.new(10)) { }` must call the seed's own `+` | a non-scalar seed skips the fold entirely |
| `test_issue_2926` | PASS → BUILDFAIL | analyzer says poly but the emitted array is `Array(Int64)` | the blockless fold is pinned-container only |

After the narrowing all 48 changed programs were re-run: 31 PASS, 2 DIFF,
15 BUILDFAIL, with exactly three status changes, all gains.

## Result

- `test_sum_empty_block_body`: BUILDFAIL → PASS.
- `test_sum_non_numeric_raises`: BUILDFAIL → PASS.
- `test_empty_array_const`: BUILDFAIL → PASS (its `read_nums.sum` is a pinned
  `Array(SpValue)` fold).
- No regressions. Gate green.

The remaining `zero` member, `test_boxed_float_array_empty_sum`, needs
union-receiver dispatch (`Array(Float64) | Int64`) and is a separate rung.
