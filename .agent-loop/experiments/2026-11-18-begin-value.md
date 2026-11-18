# A `begin` used as a VALUE names its body tail as a value position

Date: 2026-11-18 (iteration 32)

## Hypothesis

`y = begin; n.times { |i| i }; rescue; 0; end` emitted the `times` call through
`cr_emit_stmts` with no value context, so Crystal typed the begin's body arm
`Nil` and `y + 1` failed (`undefined method '+' for Nil`). Ruby's begin answers
its body's last expression, exactly like the folded-`if` rung (iteration 31):
the body tail needs a value-only tail (`fold_tail`, not `tail_value`, so a
trailing index read keeps `[]?`).

## Measurement of the value context (instrumented build)

Temporary `fprintf` in both `NK_BeginNode` arms of `cr_emit_expr` and
`cr_emit_stmt`, emitting `id`, `cur_ctx.value`, `ctx.value`, `tail_value`,
`fold_tail` for `test/proc_iterator_ends_value_begin.rb`:

```
[DBGV] begin id=2156 cur=1 ctx=1 tail=2169 fold=0   # y = begin ... end (RHS)
[DBGV] begin id=2188 cur=1 ctx=1 tail=2201 fold=0   # y = begin ... end (RHS)
[DBGV] begin id=2253 cur=1 ctx=1 tail=2272 fold=0   # y = begin ... end (RHS)
[DBGS] begin id=2127 cur=1 ctx=1 tail=2127 fold=0   # proc body tail
[DBGS] begin id=2219 cur=1 ctx=1 tail=2219 fold=0
...
```

So: the expression arm is reached exactly for a begin used as a value (an
assignment RHS, an argument) and `tail == id` in the statement arm for a begin
that IS the method/block body tail. Neither `cur_ctx.value` nor `ctx.value`
distinguishes the discarded case (both are 1 on the assignment RHS), which is
why the signal is the emission path itself plus the tail id.

## Fix

- `g->begin_value` records "this begin's value is used": set by `cr_emit_expr`'s
  `NK_BeginNode` arm, and to `(id == tail_value || id == fold_tail)` by
  `cr_emit_stmt`'s arm (a discarded begin gets 0).
- `cr_emit_begin_value_stmts()` names the body / rescue-clause / else-clause tail
  as `g->fold_tail` while emitting it and restores it, mirroring
  `cr_emit_if_folded`. The early "no clauses, protects nothing" path takes it too
  so a bare value begin works.
- The target's remaining seam: `p6.call([1,2]).size` where the proc body is
  `begin; a.each {}; rescue; 0; end`. Crystal types the proc return
  `Array(Int64) | Int64`, and `.size` does not compile on the union. A first
  attempt added `(TY_POLY && !cr_node_is_spvalue)` to the union `size`/`length`
  arm: measured over the changed 39 programs it gave `test_proc_iterator_ends_value_begin`
  REFUSED->PASS but **6 PASS->DIFF** (`test_call_plan_pinned_target`,
  `test_poly_dispatch_long_class_name`, `test_poly_dispatch_mutated_string`,
  `test_poly_enumerator_size`, `test_struct_member_size_reader`,
  `test_zip_many_operands`) and 4 REFUSED->DIFF/BUILDFAIL exposures — reverted.
  The landed predicate `cr_call_returns_begin_union` is narrow: a `.call` on a
  local bound to `proc { }` / `lambda { }` / `-> { }` whose body tail is a
  `BeginNode` with a rescue or else clause. `sp_len_any` then answers the runtime
  arm. Only the target reaches it in the corpus.

## Commands and result

```
bin/spinel --target crystal test/proc_iterator_ends_value_begin.rb -S > p.cr
crystal build --release -o p.bin p.cr && ./p.bin
ruby test/proc_iterator_ends_value_begin.rb
diff -u <ref> <got>        # byte-identical
```

Corpus harness over the 20-program iteration-30 set (5 BUILDFAIL, 1 DIFF, 14
PASS; `test_proc_iterator_ends_value_begin` now PASS, `test_next_through_rescue_ensure`
re-checked separately: PASS). Emission manifest delta is exactly two programs:
`test_next_through_rescue_ensure` (PASS held) and
`test_proc_iterator_ends_value_begin` (REFUSED->PASS at the baseline; BUILDFAIL
at HEAD).

## Verdict

Land. `test_proc_iterator_ends_value_begin` BUILDFAIL->PASS; 0 PASS
regressions; full `crystal_agent_gate.sh` green (agree=122 refuse=17
diverge=0). The `test_gc_root_fixed_param_arg` inventory row stays owed to the
next full-run adoption (iteration 30's exposure, unchanged by this rung).
