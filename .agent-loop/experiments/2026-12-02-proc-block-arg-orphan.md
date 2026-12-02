# The `proc { }` bucket: the `&pr` orphan read, and what is left (2026-12-02)

Item (STATE `## NEXT`): the `proc { }` literal rung. The bucket heads the
obstacle survey at 41 sole-obstacle programs (`method 'proc' is not in the
Crystal subset`), plus 24 more whose sole reason is `a lambda/proc`.

## Hypothesis

`cr_scan_proc_literals` claims `proc { }`/`Proc.new { }`/`-> { }` only when every
READ of the bound local is the receiver of a `.call` at the literal's own arity
(`cr_proc_local_uses_ok`). A `&pr` use was believed to be an unclaimed shape.

## Measurement 1 — what the analyzer does with `&pr`

`bin/spinel --dump-ast` on `pr = proc { |x| x * 2 }; p [1,2].map(&pr)` shows the
call's `block` as a `BlockArgumentNode` whose `expression` is the read. But the
EMITTER's node table (a debug print over every `CallNode` with a `block`) shows
`map`'s block is a SYNTHESIZED `BlockNode`:

```
map { |__fwd_15_0| pr.call(__fwd_15_0) }
```

The analyzer already lowers `&pr` into a real block that calls the proc, exactly
the shape Crystal can spell (`lv_pr.call(x)` on a `->(x : Int64) { }`). The old
`BlockArgumentNode` (and the read inside it) stay in the table as ORPHANS of the
pre-lowering tree; the emitter never walks them.

`cr_proc_local_uses_ok` iterates the whole node table, so it saw the orphan read
first, could not match it to a `.call`, and returned 0 — refusing the literal
before the live, perfectly spellable `.call` in the built block was ever
examined. That is the whole bucket's first obstacle.

## Measurement 2 — the four programs the orphan fix moves

With the orphan read ignored, the emitter over the 797 `proc`-mentioning programs
changes REFUSED→emits for exactly four:

| program | crystal build | result |
| --- | --- | --- |
| `test_lifted_block_class_method_self_cls` | ok | **PASS** |
| `test_array_new_block_argument` | ok | **PASS** |
| `test_each_index_forwarded_proc` | `no overload matches 'Proc(Int64, Nil)#call' with type Int32` | BUILDFAIL |
| `test_string_gsub_block_arg` | `wrong number of arguments for 'String#gsub' (given 2, expected 0..1)` | BUILDFAIL |

Both build errors are structural, not incidental:

- Crystal's `each_index` yields **Int32**; Ruby's index is an Integer, so the
  proc parameter the analyzer types `TY_INT` (spelled `Int64`) cannot take it.
- Ruby's `gsub(pattern, replacement, &proc)` IGNORES the block; Crystal's
  two-argument `gsub` takes no block at all, so a correct translation would have
  to drop the block (and `gsub(pattern, &proc)` — one argument — really does use
  it, so one rule cannot cover both).

So `cr_proc_lowered_call_ok` refuses both shapes by name, keeping the honest
refusal instead of shipping a build error.

## Measurement 3 — the rest of the bucket

Of the 41 sole-obstacle `proc` programs, 39 keep their refusal; each was read
and its next seam is a known parked rung, not a `proc` rung:

- **Ruby's non-lambda Proc control flow / lenient arity** (the HARD half):
  `toplevel_proc_return{,_ensure}`, `proc_return_{ensure_raise,nested_ensure}`,
  `ensure_dropped_exception_no_cause`, `issue_3026` (valued `next`),
  `int_unbox_nil_{ops,sentinel}`, `scalar_class_test_reads_nil`,
  `proc_call_array_autosplat` (autosplat).
- **A Proc VALUE that escapes or crosses a method boundary**: `proc_closure`,
  `proc_cell_capture_marked`, `proc_compose_intermediate_rooted`,
  `proc_poly_slot_object_arg_user_call`, `proc_called_from_two_scopes`,
  `proc_param_returns_of_every_call`, `poly_proc_aref`,
  `hash_default_proc_gc_scan`, `poly_int_index_str_sym_hash`,
  `paren_arg_{poly_later_growth,shared_string_poly_receiver}` (`SH = proc { |x|
  x << "" }` on a constant), `gc_minor_byref_lent_slot`,
  `inlined_param_cell_binding`, `lifted_block_*` siblings,
  `proc_positional_hash_user_call` + `proc_poly_slot_object_arg_user_call`
  (keyword parameters — the keyword/rest bucket).
- **A captured String mutated through the proc** (the shared-handle rung):
  `string_param_mutate_byref`, `string_proc_param_store`,
  `string_yield_line_user_{each_line,foreach}`, `yield_param_{ivar_,}block_rebind`,
  `paren_arg_shared_string_poly_receiver`.
- **A keyword/rest parameter in the proc's own signature**: `array_eq_cross_kind`
  (`|*a, b|`).
- **Other parked seams**: `mutex_class_alias_reopen` (`K = Mutex.new.class`
  then `class K` — the class-value rung), `rescue_binding_captured_local`
  (a rescue variable captured with two writes), `proc_anon_dot_call` (a method
  TAIL returning a Proc, and a ternary receiver), `scan_subject_case_when_param_proc`
  (`case/when` calling a proc).

Conclusion: the `proc` bucket is PARKED beyond the orphan-read slice; its
remaining members are counted in the parked rungs above, not here.
