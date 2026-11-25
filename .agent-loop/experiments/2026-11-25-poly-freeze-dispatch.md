# 2026-11-25 — freeze/frozen? on a POLY or union receiver (iteration 67)

Item: `## NEXT` — the per-kind `freeze`/`frozen?` dispatch at the call, in the
shape of `sp_count0`, for the 14 corpus programs whose SOLE spinel obstacle is a
`freeze`/`frozen?` the emitter refuses.

## Hypothesis

`freeze`/`frozen?` reach every Ruby object through `Kernel`, so a poly/union
receiver can be answered by an inline `case` on the runtime kind: immediates →
self/true, `SpStr`/containers/one arm per emitted class → the `SpFrz` registry,
catch-all → Ruby's `NoMethodError`.

## Census (current binary, `SPINEL_CRYSTAL_WHYS=1`, `/tmp/exp/inc67/`)

All 14 candidates still refuse with freeze/frozen? as their ONLY obstacle
(`(1 total outside the subset)`), none emits:

`array_concat_shared_operands:40`, `boxed_matchdata_string:5`,
`cached_store_nilable_value:49`, `class_value_own_name_dispatch:30`,
`dispatch_raise_arms_fallback_param:15`, `each_with_index_map_interp_handle:3`,
`hash_dup_recursive_poly_param:50`, `merge_boxed_source_block_through_param:107`,
`obj_array_self_ref_walk:71`, `rbs_hash_return_box:13`,
`share_poly_passthrough_literal:9`, `spliced_tail_case_published_call:56`,
`struct_block_constant_init:8`, `toplevel_self_main:8`.

They split into four sub-shapes, and only the fourth is sound today:

1. **`frozen?` observed after a container `freeze`** (`array_concat_shared_operands`
   `arr << 5` after `[..].freeze`; `obj_array_self_ref_walk`; `cached_store_nilable_value`,
   whose `a[i] = v` store is on a *parameter*, which `cr_frz_index_store` does not
   claim). Requires the write-site frozen check to cover every container mutation
   form, which `cr_scan_container_freeze` proves only for a single-index store on a
   local/ivar/global.
2. **the frozen bit surviving `clone`/`merge`** (`hash_dup_recursive_poly_param`
   `p cl(f).frozen?` where `cl` is `arg.clone`; `merge_boxed_source_block_through_param`;
   `rbs_hash_return_box`; `struct_block_constant_init`). Ruby's `clone` copies the
   bit, `dup` does not. `cr_scan_container_freeze` **explicitly vetoes the whole
   program** for that reason — its own words: *"any `frozen?` read, whatever its
   receiver: a cloned container's bit is not tracked here, so the answer could be
   wrong for the frozen one"*. `SpFrz` keys a container by `object_id`, so a clone
   answers false where CRuby answers true: shipping the dispatch would turn these
   four REFUSEDs into DIFFs.
3. **a String's frozen bit** (`class_value_own_name_dispatch` `k.name.frozen?` →
   true; `boxed_matchdata_string` `m.string.frozen?`; `share_poly_passthrough_literal`
   and `dispatch_raise_arms_fallback_param`, both `(t << "!" unless t.frozen?; t)`;
   `spliced_tail_case_published_call`). Ruby's answer depends on where the String
   came from — the `frozen_string_literal` magic comment (which the corpus oracle
   runs WITHOUT, so a literal is unfrozen there), `+@`, `dup`, `MatchData#string`,
   `String#to_s` of a frozen receiver. The model carries none of that provenance:
   an immutable Crystal `String` and a mutable `SpStr` are two different emitted
   kinds, and `SpFrz.key` content-keys anything that is not a `Reference`. A
   per-kind arm would answer one static value for every String and be wrong for
   half the shapes — the same gap the earlier run's iteration 685 answered only for
   a literal it could read the `fzl` flag of.
4. **top-level `self`** (`toplevel_self_main`): exact, and the only one of the four
   with no model missing. `SpMain` is a synthesized Crystal `Reference`, so
   `frozen?`/`freeze` are undefined there today (hence the refusal). CRuby 4.0.9
   probed:

   | shape | CRuby |
   |---|---|
   | `p self.frozen?` | `false` |
   | `p self.freeze.equal?(self)` | `true` |
   | `p self.freeze.frozen?` | `true` |
   | `p self.dup.frozen?` (after freeze) | `false` |
   | `p self.clone.frozen?` (after freeze) | `true` |

## What was landed

The fourth shape only. `codegen_program_crystal` reopens `SpMain` (gated on
`uses_main_object`, and on the program defining none of `freeze`/`frozen?`/`dup`/
`clone` itself) with the bit in an instance variable initialised to `false`:
`frozen?` reads it, `freeze` sets it and answers self, `dup` answers a fresh
`SpMain` (Ruby's `dup` drops the bit), `clone` answers a fresh one carrying the bit
(through a `protected sp_frozen_set`, since Crystal forbids `other.@iv = …`). The
call arm in `cr_emit_call_general` claims `freeze`/`frozen?` for a `SelfNode`
receiver in a scope whose self IS main (`!self_subst`, `cur_class < 0`,
`!in_type_body`, `uses_main_object`), and emits the plain method call; a class
body, an `instance_eval` block and every other receiver keep the old refusal.

`c.@sp_frozen = @sp_frozen` is not Crystal: the first build died with
`unexpected token: "="` at that line, hence the protected writer.

## Measurement

`test/toplevel_self_main` now emits (`unsupported=0`) and dies in Crystal at its
NEXT seam — `a = []` … `a = nil` is `type must be Array(String), not
(Array(String) | Nil)`, the parked nilable-local model. So the step is
**0 PASS, one REFUSED→BUILDFAIL exposure** (`experiments/` records it as debt, not
a regression).

Regression surface = every program whose emission carries `SP_MAIN` (19, found by
grepping `.agent-loop/corpus/20261125-054408/work/*.cr` and mapping the keys back
through `scripts/crystal_corpus_list.sh`) plus the five programs that mention
`self.frozen?`/`self.freeze`/`self.dup`/`self.clone`: 25 programs through
`scripts/crystal_corpus.sh`. Against that run: **14 PASS held, 0 regressions**,
4 DIFF held, `test_struct_block_anonymous_name` BUILDFAIL→DIFF (that is n96, whose
row is owed at adoption), `test_toplevel_self_main` REFUSED→BUILDFAIL.

First obstacle of the five, after this change: `implicit_self_universal_surface`
`method 'hash'`, `range_dup_unfrozen` a poly/unknown ivar, `share_strings_frozen_reads`
`frozen?` (line 23 is `@buf.to_s.frozen?` — sub-shape 3, the mutable-String
provenance; 13 programs share that obstacle), `share_strings_nil_self_route`
`String#<<`, `to_enum_guard_self_copy` a class-body statement.

## Conclusion / the unblock for the union dispatch

The per-kind dispatch is NOT the missing piece: three of the four sub-shapes need
facts the model does not carry. In ascending cost:

1. `frozen?` on a poly/union receiver **whose program has no `freeze` call at all**
   (`g->has_freeze_call == 0`) is already exact — true for the immediates, false for
   containers/`SpStr`/user objects — EXCEPT for a union that may hold a plain
   String. Measured: no corpus program reaches it (every `frozen?` in the census is
   either String-faced or follows a `freeze`), so nothing was shipped.
2. Container `freeze` + `frozen?` needs the bit to survive `clone` (and to be
   dropped by `dup`) for `Array`/`Hash`/`SpStr`, i.e. intercepting those two names
   on a container receiver and re-registering, or a per-container frozen flag. That
   retires the `cr_scan_container_freeze` veto and opens sub-shapes 1 and 2.
3. A String's frozen bit needs provenance: which emitted `String`s are Ruby-frozen
   (`fzl` literal flag, `+@`, a frozen receiver's `to_s`), and an identity key for
   `SpFrz` that is not `hash` for a `String`.
