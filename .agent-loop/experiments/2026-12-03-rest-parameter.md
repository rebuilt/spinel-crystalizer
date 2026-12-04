# The plain REST parameter (`def f(*args)`)

## Item

`keyword/rest parameters` was the largest sole-obstacle bucket left after the
keyword rungs: 35 of the 547 programs whose source declares a `*rest` parameter
had that refusal as their ONLY obstacle. Within those 35, 23 are rests without
posts (`def f(*a)`, `def f(a, *rest)`), some with declared keywords
(`def f(*a, k: 1)`); the rest are Ruby's post-rest (`def f(*a, z)`) or `**nil`
shapes that the keyword rungs deliberately keep refused.

## Hypothesis

Crystal's splat binds a **Tuple**; Ruby's rest is an **Array** the analyzer
types as the poly array (`--emit-types` says `poly_array`). Emitting the splat
under a generated name and materializing Ruby's Array in a body prologue
(`args = sp_rest(__sprN)`) should let every body read the Array Ruby reads.

## Probe

`/tmp/exp/rest/t1.cr` hand-built the shape against Crystal 1.21:

```crystal
def sum(*sp)
  nums = sp.to_a
  total = 0
  nums.each { |n| total += n }
  total
end
puts sum(1, 2, 3)   # 6
puts sum()          # 0   -- but Tuple().to_a is Array(NoReturn), see below
```

`Tuple#to_a` gives the exact element union per instantiation, which is what
makes a heterogeneous call (`f(1, "a")`) typecheck per member. The EMPTY
instantiation is the trap: `().to_a` is `Array(NoReturn)` and Crystal's
`Array(NoReturn)#sum` answers `[]`, not Ruby's `0` (probe `t4.cr`). A
compile-time branch on the tuple's size fixes it (`t5.cr`):

```crystal
def sp_rest(vals : Tuple(*T)) forall T
  {% if T.size == 0 %}
    Array(Int64).new
  {% else %}
    vals.to_a
  {% end %}
end
```

A second probe (`t2.cr`) confirmed Crystal accepts a splat followed by named
parameters (`def f(*sp, foo : Int32 = 0)`), so `def f(*a, k: 1)` is expressible;
a kwrest beside a rest is NOT (the rest is positional, so the kwrest hash could
not be told from its elements) and stays refused.

## Implementation

- `cr_emit_method` accepts a rest when there are no posts and no kwrest; the
  signature writes `*__sprN` and the body prologue writes `args = sp_rest(...)`.
  `sp_rest` is a gated helper (`uses_rest_param`).
- A call into a rest callee: `cr_arg_in_rest` makes every argument at/after
  `rest_idx` an ELEMENT of the rest rather than the rest parameter, so the
  per-parameter conversions (`cr_arg_needs_nn`, the poly/spstr/gap array
  literal spellings, the index-read assert) stand down there.
- The keyword-argument guard's positional upper bound is unbounded for a rest
  callee and the error text is Ruby's `expected N+`.
- Two pre-existing gaps the unblocked programs exposed, fixed with the rung:
  - the poly `to_i(base)` / `to_i` helpers had no arm for a PROGRAM class that
    defines `to_i` (a union test reached the raising catch-all), so
    `cr_emit_to_i_class_arms` emits one restriction per such class;
  - a getter answering a nilable boxed ivar (`@v : SpValue?` from a synthesized
    initialize) used as a CONDITION was tested as Crystal truthiness, so a boxed
    `false` took the then-branch; the gated `sp_truthy_opt` asks Ruby's
    nil/false rule.
  - the `to_s(io)`/`inspect(io)` delegation is emitted when every parameter is
    optional, so `p obj` on `def inspect(indent = 0)` reaches the program's
    method (`test_display_method_optional_params`).

## Measurement

The 35 sole-obstacle programs re-ran through the corpus harness, then the whole
emission-manifest delta (48 programs) re-ran:

- **21 REFUSED→PASS**, byte-identical to CRuby
  (`begin_arg_past_64_arguments`, `block_shadows_non_required_param`,
  `bound_method_rest_args`, `call_operand_past_64_in_order`,
  `display_method_optional_params`, `issue_3114`, `issue_3142`, `issue_3204`,
  `issue_3281`, `issue_3317_reader_concat_splat`,
  `kernel_reopen_in_engine_branch`, `kwargs`, `method_arity_builtin`,
  `method_missing_explicit`, `one_string_write_unsupplied_io`,
  `poly_dispatch_splat_args`, `poly_to_i_base_user_to_i`,
  `rest_param_keyword_argument`, `share_call_past_plan_method_missing`,
  `splat_heterogeneous_call`, `splat_into_zero_arity_builtin`) plus 12
  baselined PASSes that re-emitted and held;
- 14 REFUSED→BUILDFAIL exposures at each program's next unrelated seam
  (Ruby arity errors for a non-keyword callee, a nilable reader at a String
  parameter, `Process.daemon`, `String#index` with no argument, a nilable
  mutable String at `<<`, and the array-reassignment shape);
- 0 PASS regressions, 0 new DIFF (two REFUSED→DIFF shapes were measured on the
  way: the poly `to_i` class arm and the nilable boxed condition; both fixed
  above rather than shipped).

## Rejected

- Boxing the rest into `Array(SpValue)` (the analyzer's spelling): the probe
  showed the body's element arithmetic then goes through boxed dispatch, which
  is a much larger rung; the Tuple→Array materialization keeps the concrete
  element type Crystal already inferred per call site.
- Emitting a rest beside a kwrest as `(*a, **h)`: not expressible (see above).
