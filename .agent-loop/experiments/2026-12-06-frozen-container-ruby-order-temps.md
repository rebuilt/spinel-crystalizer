# n306 — the frozen-container model's Ruby-order impure-argument rung: measured, REVERTED

Date: 2026-12-06 (iteration 21 of the 2026-12-06 run). HEAD before and after:
`eec2ba6d8` (phase n305). No source change lands: the full gate is green at HEAD
(`GATE: green`, manifest 2,874 emitted / 6,285 refused, DIFF inventory 38 rows,
difference ledger `agree=178 refuse=18 diverge=0`).

## Hypothesis

Phase 916 landed Ruby's frozen bit for user objects, 917 the statically frozen
String receiver, n305 the builtin exception classes. What is left of that family
is a container (`Array`/`Hash`) that is frozen at run time and then mutated. The
emitter refuses `freeze`/`frozen?` on such a receiver because it cannot model the
check: `cr_scan_container_freeze` walks the program and, unless every mutation
path can be guarded, raises a program-wide veto and the `gone[]` table refuses
`freeze` by name.

The one piece I could name was the **impure argument**: Ruby evaluates the
receiver, then the argument, then raises `FrozenError`, so

    a = [1]; a.freeze; a << (a << 2)     # CRuby: a is [1, 2] BEFORE the error

needs the receiver and the argument bound to temps in Ruby's order before the
`SpFrz.check`. Hypothesis: that rung, plus the `[]=` store, turns the frozen
container programs into PASSes.

## Experiment 1 — the census (fresh, at HEAD)

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <prog> -S` over all 9,159
programs (logs kept in `/tmp/exp/n306/whys_all/`, 9,159 files; the same corpus
`crystal_obstacle_survey.sh` builds, so the aggregation is comparable).

| measure | count |
| --- | --- |
| programs that mention `freeze`/`frozen?` at all | 377 |
| programs that emit a container-freeze refusal | **33** |
| of those, programs whose ONLY obstacle is that refusal | **3** |

The three sole-obstacle programs, each with the exact veto that keeps its
`freeze` refused (`VETO:` is a debug print of the scan's decision):

| program | veto |
| --- | --- |
| `test_rbs_hash_return_box` | `[]= recv-kind=42 argc-hint` — the index-store path does not model that receiver kind |
| `test_merge_boxed_source_block_through_param` | `mutator merge! recv-kind=30` — `merge!` on the boxed hash is not in the mutator table |
| `test_struct_block_constant_init` | `freeze not counted (block=0 struct=1)` — a `freeze` inside a Struct block is not counted by the scan |

None of the three is an impure-argument problem. So the hypothesis was already
suspicious before any code: the rung I could write does not sit on any program's
critical path.

## Experiment 2 — the rung, built and probe-verified

Implemented in `src/codegen_crystal.c` (kept at `/tmp/exp/n306/mine.c`; 198 added
lines over `/tmp/exp/n306/base.c`, revert with
`git checkout src/codegen_crystal.c`). The pieces, with their real names:

* `cr_frz_subtree_writes(g, node, name, depth)` — does this subtree write a given
  local (an assignment, an `op=`, a `<<`/`push` whose receiver is that local): the
  only thing that makes an argument provably effect-free;
* `cr_emit_frz_temps_mutator(g, id, b)` — bind receiver and argument to temps from
  `g->tmp_seq` in Ruby's order, `SpFrz.check(<recv>)`, then re-emit the original
  node with the temps substituted through `g->frz_subs[]` (`CR_FRZ_SUBS` slots),
  consumed in `cr_emit_expr`'s local-read path; the check itself is requested with
  `g->frz_check_recv`, which `cr_emit_recv` wraps around the receiver;
* the receiver-kind test of the existing `cr_frz_index_store` widened so a
  class-variable and constant read may also be bound (the `[]=` twin), keeping the
  existing `cr_frz_operand_pure` fast path untouched for an effect-free key/value;
* a receiver the binding cannot name — `self`, a call — stays refused.

The existing model was reused, not replaced: `cr_scan_container_freeze`,
`cr_frz_checked_mutator`, `cr_frz_index_store`, `uses_container_freeze` /
`uses_frozen_model` / `uses_frozen_error` all already exist at HEAD.

Probes (`/tmp/exp/n306/p4.rb`, `p5.rb`, `p6.rb`, built and run) were
byte-identical to CRuby: the frozen path raised
`can't modify frozen Array: [1]` with `a` already grown by the argument's side
effect, and the unfrozen path appended twice — i.e. the design is *correct*.

## Measurement — 0 PASS for 4 exposures

Emission manifest delta is **exactly four programs**, and all four go
`-` (REFUSED) → a hash (emitted, and then a BUILDFAIL):

    test_array_frozen_delete_clear          REFUSED -> BUILDFAIL
    test_each_with_index_map_interp_handle  REFUSED -> BUILDFAIL
    test_obj_array_self_ref_walk            REFUSED -> BUILDFAIL
    test_poly_from_typed_array_widen_root   REFUSED -> BUILDFAIL

None of the three sole-obstacle programs moved (their vetoes are unrelated to the
argument order, per the table above). A 22-program subset (the four exposures,
the three sole programs, six frozen-model canaries, nine neighbours) reported
18 PASS, 4 CRASH — and the crash was mine, see below. **Net: 0 PASS gained, 4
REFUSED→BUILDFAIL.** Per the loop's rule that a change may not trade honest
refusals for build errors without a PASS, the rung was reverted:
`git checkout src/codegen_crystal.c`, and the manifest is back to HEAD's
`2,874 emitted / 6,285 refused` (`scripts/crystal_emission_manifest.sh check`
green).

Each of the four exposures sits on a *different* parked rung, so none is a cheap
follow-on: `sp_splat_list`'s missing `to_ary` conversion type, the emitted-union
member list (a `case` per union member), the boxed-container model
(`sp_store_any` widening for `Array(Int64)` + String), and mutable-String Array
elements (the shared-handle model).

## Finding — a latent emitter crash, worth keeping in mind

The first version consumed the substitution in `cr_emit_expr` with

    for (int i = 0; i < (int)(sizeof g->frz_subs / sizeof g->frz_subs[0]); i++)
      if (g->frz_subs[i].id == id) { buf_puts(b, g->frz_subs[i].name); return; }

and **41 programs SEGFAULTed** (exit 139, `/tmp/exp/n306/crash.log`: every
keyword-splat / forwarding program, `test_kw_splat_*`, `test_forward_args_*`,
`test_method_repeated_keyword`, …). Cause: `cr_emit_expr` is called with `-1` for
an absent subexpression (an absent block or receiver), and the installer leaves an
unused slot at `id = -1` with `name = NULL`, so `-1 == -1` matched and
`buf_puts(b, NULL)` → `strlen(NULL)`. The guard is a test on the slot's id
(`if (g->frz_subs[i].id >= 0 && …)`), not on the slot's contents. Any future
node-substitution mechanism must do the same, and must not `return` without having
emitted something (a silent empty emission produces malformed Crystal, which is
how the first `argc + 1 > CR_FRZ_SUBS` bail-out behaved).

## Cheapest unblock, for the frozen-container family

The family is 33 programs, 3 of them sole. Land, in order of decreasing size:
(i) the `[]=` path for `recv-kind=42` and (ii) `merge!` on the boxed hash in
`cr_scan_container_freeze`'s mutator table — each clears one named program, whose
emission must then be re-run through `scripts/crystal_corpus.sh` because a lifted
veto re-emits the whole program; and (iii) count a `freeze` inside a Struct block.
A run that turns those three into PASS with 0 regressions is the re-entry
condition; the impure-argument rung here is then a *prerequisite* for the ones
that mutate with an impure argument, not a gain by itself.
