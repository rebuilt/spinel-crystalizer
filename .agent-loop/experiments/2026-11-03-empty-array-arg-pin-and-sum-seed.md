# 2026-11-03 (12) — an empty array literal takes the callee's array type, and a string-seed `sum` keeps its seed (1 BUILDFAIL→PASS)

## Entered from `test_array_sum_float_init`

The frontier row was the `sum`-with-float-seed sibling. Emitted, it failed at

```
ai(Array(SpValue).new)          # expected Array(Int64)
```

`def ai(x); x; end` is monomorphized `x : Array(Int64)` from its non-empty call
sites, but the EMPTY literal at `ai([])` fell through to the boxed carrier
because the analyzer left that node poly. The callee's own parameter type already
fixes the element type, so the empty-literal arm now asks for it
(`cr_arg_param_type`: parent ArgumentsNode → CallNode → callee scope → param
LocalVar type) and emits `Array(<elem>).new` when it maps to a concrete array.

That made the program build further, but it is NOT a corpus gain: it exposed a
second obstacle in `test_array_sum_float_init` (the block forms bind their
parameter as a boxed element while the emitted receiver is a concrete
`Array(Int64)`), so that row stays BUILDFAIL and is a separate rung.

## The gain it exposed

Running every emission-changed program showed `test_reduce_seed_kinds` (a
BUILDFAIL) now builds, and then crashed at `[1,2,3].sum("") { |x| x.to_s }`:
`String can't be coerced into Integer`. The block-fold arm of `sum` emitted
`sp_sum_block(recv)` and IGNORED the seed, so the fold started from Integer 0
instead of `""`. Ruby starts from the seed (`"> ab"` for `["a","b"].sum("> ")`).
The arm now emits a new gated `sp_sum_block_seed(recv, seed)` for `argc == 1`,
whose accumulator is `sp_box(init)`; `sp_add_any`'s String arm concatenates.

## Result

`test_reduce_seed_kinds` is byte-identical to CRuby (**BUILDFAIL→PASS**; its
`[]` seeds also needed the pin above). Manifest delta is 12 programs; all were
re-run through the corpus harness: five held PASSes stay PASS (they include the
other two `sum`-with-seed programs, `test_array_sum_concat_init` and
`test_sum_non_numeric_raises`), the target goes PASS, and the remaining five
BUILDFAILs stay BUILDFAIL. 0 regressions.

Residual: `test_array_sum_float_init` needs the block parameter over a
concrete-array receiver to stop unboxing (the analyzer calls the receiver poly
while the emitted signature is concrete).

Counts at HEAD: PASS **1,513** expected, DIFF 58, 2 rows owed.
