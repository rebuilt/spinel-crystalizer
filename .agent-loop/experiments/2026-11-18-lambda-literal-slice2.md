# `->(..) { }` / `lambda { }` as a first-class value — Item F slice 2

Date: 2026-11-18 (driver iteration 30)

## Hypothesis

Iteration 29's `proc { }` arm covers a CALL shape. The obstacle sweep lists 26
sole-obstacle programs whose only refusal reason is
`a lambda/proc (`-> {}` / `lambda` / `proc`)`, i.e. an `NK_LambdaNode`, plus 2
refused on `method 'lambda'`. Extending `cr_scan_proc_literals` /
`cr_emit_proc_literal` to the LambdaNode form (and to a bare `lambda { }` call)
with iteration 29's gates should turn some of them into PASS.

## Shape

`--dump-ast` confirms:

- `->(x) { x * 2 }` is an `NK_LambdaNode` with `parameters` = `ParametersNode`
  and `body` = `StatementsNode` (a `BlockNode`'s `parameters` is the
  `BlockParametersNode` wrapper instead — `cr_proc_params` already handles both).
- `lambda { |a, b| ... }` is an `NK_CallNode` named `lambda` with no receiver and
  a `BlockNode`, i.e. exactly the `proc { }` shape.

## Implementation

`cr_proc_lit_block` answers the block-ish node: the LambdaNode itself, or the
CallNode's BlockNode. A numbered-parameter lambda (`-> { _1 }`) is refused (the
emitter has no local for the discards). `cr_emit_expr` emits a claimed
LambdaNode through `cr_emit_proc_literal`, which now derives the block-ish node
from the value id. `cr_emit_proc_literal` now sets `g->tail_value` to the body's
tail: without it the enclosing (discarded) statement value context leaks in and
a self-returning iterator tail (`->(h) { h.each { } }`) answers nil instead of
the receiver. The bare `lambda` call is claimed only when the program defines no
`lambda` method; the `proc` early return in the scan became a per-form check
with the same effect.

## Measurement — the 26 sole-obstacle list

`/tmp/lambda26.txt` (the 26 `->` programs from iteration 28's sweep):

| arm | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| HEAD (before) | 0 | 0 | 0 | 26 |
| lambda arm | 0 | 2 | 1 | 23 |

Only 3 of the 26 are claimable at all; the other 23 keep iteration 29's gates
(a container/`&pr`/setter/curry/source_location use, a body that captures and
mutates a String, a `return`/`break`, a poly parameter). The 3 claimable ones are
not gains because each has a second, unrelated defect that the refusal hid:

- `iterator_tail_returns_receiver`: `each_pair` on a Hash and `if true then
  h.each {} else h end` both answer nil in Crystal (pre-existing DIFFs, confirmed
  with the lambda lines removed);
- `gc_root_fixed_param_arg`: a constructor boxes its arguments (`@l : SpValue`)
  so `visit`'s `is_a?` chain answers 0 (pre-existing DIFF, confirmed with the
  lambda method removed);
- `fallback_block_gets_the_missing_key`: `names.delete("bob") { |n| n << "?" }`
  yields an immutable String to the block (the pre-existing mutable-String
  block-parameter gap iteration 29 recorded).

"A sole obstacle" means the only REFUSAL, not the only bug.

## Measurement — the whole refused `->`/`lambda` surface

The 26 list undercounts: the arms that win are programmes already emitted minus
one lambda, and the 2 `method 'lambda'` programs. Scanning every corpus file
whose source mentions `->`/`lambda` and that is REFUSED in run
`20261117-220119` (744 files, 9,159-program corpus) with `-S` finds **21** that
the patched emitter claims. Their emission delta is exactly **20** programs
(one of the 21 was already emitting and unchanged), all REFUSED in the driver's
last run:

```
12 REFUSED -> PASS
  case_local_in_lambda, closure_capture_float, issue_3309_lambda_param_reassign,
  lambda_arrow_string_return, lambda_float_captures_with_float_param,
  massign_cell_captured_target, multi_arg_lambda, proc_call_value_return,
  proc_cell_opassign_returns_new_value, proc_lambda_array_of_param,
  proc_range_time_return, srange_inspect_holds_begin
5 REFUSED -> BUILDFAIL (each at an unrelated next seam)
  boxed_pair_sym_proc_in_proc      map block param type (Array | Int | Nil)
  fallback_block_gets_the_missing_key  String block-parameter `<<`
  proc_iterator_ends_value_begin   outer local typed Int64 | Nil
  proc_unknown_tail_raise          poly local calls an undefined method
  step_stmt_receiver_before_begin_arg  `step` on a Nil local
  regex_capture_scan_toproc_count  `sum` over a boxed array (`type.zero`)
2 REFUSED -> DIFF
  gc_root_fixed_param_arg, iterator_tail_returns_receiver  (above)
```

The `srange_inspect_holds_begin` gain is one of the two `method 'lambda'`
programs; `proc_introspection` (`.arity`/`.lambda?`/`.parameters`) keeps its
refusal (the Proc value model).

Ruby lambda STRICT arity needs no new gate: `cr_proc_local_uses_ok` already
requires every `.call` to carry the literal's own count, so `->(a, b) { }.call(1)`
stays refused (ledger-pinned).

## Verdict

Land. 12 gains for 8 exposures over exactly 20 programs, all previously refused;
the exposures are recorded as the inventory rows owed at the next adoption.
