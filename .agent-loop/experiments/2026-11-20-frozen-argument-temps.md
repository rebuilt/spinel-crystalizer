# 2026-11-20 — phase n5j: a Range argument is pure; the argument-temps rung measured dead

**Question (n5i's handoff).** n5i claims a container mutator at any arity and
emits `SpFrz.check(<recv>)` around the receiver, and `cr_frz_checked_mutator`
refuses the call when an ARGUMENT is not effect-free (`cr_frz_operand_pure`),
because the check would then run before the argument's own effect. n5i measured
that generalisation as "5 programs and 1 PASS beside 4 BUILDFAILs — and only if
each argument is bound in a temp BEFORE the check, which is item n5j".
Hypothesis: binding each effectful argument in a temp in front of the check gives
Ruby's order (receiver, arguments, in-method frozen check) and lands the PASS
without the exposures.

**Method.** Env-gated census (`SPINEL_FRZ_DEBUG=1`, since removed) of every veto
`cr_scan_container_freeze` records in the frozen bucket, giving each candidate's
exact vetoing mutator, argument kind and receiver kind; then the temps rung
implemented in full; then a DISCRIMINATING BUILD PAIR — the emitter with and
without the impure-argument allowance — to find out which part of the rung each
newly-emitted program actually depends on; then the emission manifest over all
9,159 programs and the corpus harness over exactly the changed ones.

**Veto census (the whole candidate set).**

| program | vetoes | vetoing node |
|---|---|---|
| `poly_slice_bang_recv_root` | 1 | `polys.slice!(2..4)` — `RangeNode` argument |
| `each_with_index_map_interp_handle` | 1 | `<<` with a `YieldNode` argument, local receiver |
| `merge_boxed_source_block_through_param` | 1 | `o.merge!(evaluated(s)) { ... }` — `CallNode` argument **and a block** |
| `array_concat_operand_order` | 10 | `concat` with `GlobalVariableReadNode` arguments |
| `array_concat_shared_operands` | 4 | 3 `CallNode` arguments + 1 global |

**What the temps rung needed, and what it bought.** Implemented: the `RangeNode`
purity; an impure argument claimed when the receiver is a plain read
(`cr_node_is_pure_read`, because there is no receiver-spelling override in
`cr_emit_call_inner` — binding an argument first would reorder it against an
effectful receiver); temps `__spfc<N>` bound inside one parenthesised group and
re-read through a `cr_emit_expr` lookup (`g->frz_arg_ids` / `g->frz_arg_names`);
`CR_FRZ_ARG_TEMPS` 8; and two guards measured in from the census — no block when
an argument binds (`o.merge!(evaluated(s)) { ... }`, the parked
`sp_hash_merge_any` model), and no argument whose subtree holds another mutation
wanting a binding of its own (`cr_frz_temps_nested`: `x << s.slice!(0)`, where
one group cannot order the two checks). That build: 2,287 emitted, delta 3
programs — `test_poly_slice_bang_recv_root` REFUSED→**PASS**,
`test_each_with_index_map_interp_handle` REFUSED→BUILDFAIL
(`sp_nil_recv(r, "[]")[0].<<("!")`: `undefined method '<<' for String`, the
immutable-String mutator family) and
`test_merge_boxed_source_block_through_param` REFUSED→BUILDFAIL (Hash `merge!`
with a conflict block: `expected block to return Int64, not Array(Int64)`).
Adding the block guard moved that last one back to REFUSED (2,286 emitted, delta
2); the experiment below moved the other one back too (2,285, what landed).

**The discriminating pair (the reason the rung did not land).** Two binaries, one
line apart (`cr_frz_operand_pure`-fails → refuse, vs → claim when the receiver is
a plain read), same source otherwise:

| program | without the allowance | with the allowance | `__spfc` temps emitted |
|---|---|---|---|
| `poly_slice_bang_recv_root` | EMITTED, 13 checks | EMITTED, 13 checks, byte-identical | 0 |
| `each_with_index_map_interp_handle` | REFUSED | EMITTED, 3 checks | 0 |

So the target PASS rides **entirely** on the Range arm — `2..4` is a
`RangeNode`, which `cr_frz_operand_pure` did not classify and so fell to the
default "impure", vetoing the whole program. And the allowance buys one program
that binds **no temp at all** (its claimed mutator is spelled by another arm),
i.e. across all 9,159 programs the temp-binding path fires for ZERO programs.
Landing the rung would add ~90 lines of emitter surface (two `CrGen` arrays, a
nested walk, a temp stack, an `cr_emit_expr` lookup) plus one exposure for zero
PASS. Not this iteration.

**Landed instead (the smallest honest step).** `cr_frz_operand_pure` gains the
`RangeNode` arm: building a Range stores its two endpoints and calls nothing, and
an absent endpoint (`(1..)`, `(..5)`) is `id < 0`, already pure. Seven lines,
including the comment.

| program | before | after |
|---|---|---|
| `test_poly_slice_bang_recv_root` | REFUSED | **PASS** (byte-identical to CRuby) |

Manifest delta is **exactly one program** — the first frozen-model step of this
run with no exposure: 2,285 emitted / 6,874 refused. No new DIFF, inventory still
32 rows. Gate green: reject-test PASS, manifest PASS, inventory PASS, ledger
agree=129 refuse=16 diverge=0.

**Unblock for the temps rung (if a program ever needs it).** The gate is a
program where the argument's effect is observable AND the claim survives on the
argument being claimed rather than refused — none exists in the corpus, so the
next attempt should start by re-running the census (`SPINEL_FRZ_DEBUG=1` prints
in `cr_scan_container_freeze`) rather than re-building the machinery, which is
recorded in this note's implementation list.

**Harness/tooling gotchas measured this turn** (the 2026-11-18 note is still
right, and two more): `scripts/crystal_corpus.sh <list> <dir>` writes
`<dir>/ref.out`, `<dir>/got.out`, `<dir>/got.err` per program (no per-program
names, so a multi-program run overwrites), and takes TEST paths (`test/foo.rb`),
not bare names; and a compiler copy outside the repo cannot emit at all — the
builtins resolve beside the binary, so a second build for an A/B must be run as
`bin/spinel-<variant>` inside the repo (the failure mode is
`builtins/enumerable.rb not found beside the compiler`, which the harness reports
as a REFUSE).
