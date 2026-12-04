# The order-preserving checked mutator: measured, then reverted

Iteration 67 (2026-12-04). The assigned item: spell a frozen-checked container
mutator whose ARGUMENTS have observable effects in Ruby's order (evaluate the
receiver and each argument first, then run the check inside the method), instead
of the current `SpFrz.check(recv).m(args)` spelling that checks first and
therefore still requires `cr_frz_operand_pure` for every argument.

## Instrumentation (first step)

A local `SPFRZDBG` build printed every scan veto in `cr_scan_container_freeze`.
The two named targets veto exactly on their impure-argument mutations, and
nothing else:

| program | veto |
| --- | --- |
| `array_concat_shared_operands` | 4 `concat` sites, every argument a `CallNode` (the analyzer's implicit `to_ary` conversion) |
| `merge_boxed_source_block_through_param` | `merge!` with a block and one `CallNode` argument |

## The rung, as implemented and measured

`cr_frz_checked_mutator` accepted impure arguments (keeping the splat / keyword /
block-argument refusals and capping the call at 7 arguments); the emitter arm
bound the receiver through `cr_emit_recv` and every argument into `__spfzN`
temps in Ruby's order, then emitted the call with those node ids substituted by
the temp names (`CrGen.subst_id`/`subst_name`, consulted at the top of
`cr_emit_expr_raw`), with `frz_check_recv` still wrapping the (now temp-named)
receiver. The pure-argument spelling was left byte-identical.

Manifest delta over the whole corpus was exactly **7 programs**, and every one
of them moved REFUSED -> BUILDFAIL — zero PASS:

| program | next seam after the lift |
| --- | --- |
| `test_array_concat_shared_operands` | `Array(Int64)#concat` given `Array(Int64) \| ConcatMutator` (the implicit `to_ary` call's inferred union) |
| `test_array_concat_operand_order` | `undefined method 'concat' for T` in the generic `sp_concat_n_frz` (union receiver) |
| `test_array_frozen_delete_clear` | `b[0].clear()` on `Array(...) \| Nil` |
| `test_each_with_index_map_interp_handle` | `r[0].<<("!")` on a String element (mutable-String element handle model) |
| `test_obj_array_self_ref_walk` | `x.name` on an `SpValue` (boxed poly receiver) |
| `test_merge_boxed_source_block_through_param` | `merge!`'s block answers `Array(Int64)` where the receiver's values are Int64 (boxed VALUE widening — Crystal's Hash is invariant) |
| `test_poly_from_typed_array_widen_root` | `sp_store_any(Array(Int64), String)` (boxed store) |

## Conclusion

The rung is CORRECT but corpus-neutral: no program that reaches the impure path
is one seam away from a PASS, and all seven were honest refusals before. Landing
it would replace 7 REFUSED with 7 BUILDFAIL and gain nothing, which is a strict
regression in the honesty accounting, so it was reverted and the tree kept at
HEAD (`git diff` empty for that work).

The unblock for the pair is not this spelling: each target needs a different
downstream model —
`test_array_concat_shared_operands` needs the analyzer's implicit `to_ary`
conversion to be typed as the converted Array (it currently carries
`Array(T) | <receiver class>`),
and `test_merge_boxed_source_block_through_param` needs a Hash whose VALUE slot
widens to a foreign kind, which is the parked boxed-container model (a Hash is
invariant in Crystal; the receiver is mutated in place, so a new boxed hash
cannot stand in for it).
Both are recorded in `BLOCKERS.md`.

## What landed instead

`Symbol#object_id` on a statically unknown receiver (phase n251): a program that
reads `object_id` on a POLY/UNKNOWN receiver *and* mentions a Symbol gains a
`struct Symbol` reopen defining `object_id` as `hash.to_i64!` — the same formula
`sp_object_id`'s Symbol arm already uses — so the plain spelling compiles where
the runtime value is a Symbol, and agrees with the helper where it is not.
`test/object_id_symbol_distinct.rb` BUILDFAIL -> **PASS** byte-identically.
