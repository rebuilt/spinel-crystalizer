# Boxed-element dispatch: values/keys, fetch, and poly-typed bound locals (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 712).

## Frontier item

The boxed-element method surface (STATE item 1): a call on a value read from a
widened `Array(SpValue)`/boxed hash. Iteration 710 measured three coupled facts
and recorded their patches; this turn lands them together.

## Implemented

1. `cr_recv_pin_kind`: a zero-argument `values`/`keys` on a pinned (boxed) hash
   answers an Array of the stored SpValues, so an index read of it is a boxed
   value (`@h.values()[0].n` now emits `sp_send_any(…)`). `to_a` is excluded
   (its elements are Tuples).
2. `cr_recv_boxed`: a `fetch` on a pinned (boxed) hash answers the stored
   SpValue (`h.fetch("x").n` dispatches) — it is emitted through
   `sp_hash_fetch`, whose result IS the box.
3. The local-write arm (`NK_LocalVariableWriteNode`): a local bound from such a
   boxed read whose analyzer type is POLY/UNKNOWN is registered in `poly_elems`,
   so a call on it DISPATCHES (`v = h[k]; v.n`). The existing `spvalue_locals`
   registration already handles the case where the analyzer typed the read as a
   user class (reads unbox). The registration EXCLUDES mutable Strings
   (`cr_value_is_spstr`/`cr_read_is_spstr`): those are `SpStr` handles, not
   SpValues, and dispatching them was the first version's regression (caught by
   the targeted subset: `test_bang_result_through_shared_handle` and
   `test_string_alias_out_of_container` went PASS→BUILDFAIL with
   `sp_send_any(…SpStr)`).

## Result

`test_hash_one_class_values_bounds` BUILDFAIL→**PASS**, byte-identical to CRuby
(the program covers `values()[i].n`, `each_value`, `fetch(...).n`, several
classes in one hash, and a nil-storing hash whose value reads must still raise).
Manifest delta: 3 programs (the target plus two BUILDFAIL programs whose
emission changed without a status move, both re-run BUILDFAIL). Targeted
3-program run: 1 PASS + the 2 unchanged BUILDFAILs, no regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
