# 2026-10-29 — two type-model probes, neither landable (no source change)

The frontier is now type-model work: the 349 BUILDFAILs are nine clusters of 3
plus singletons, and every refusal bucket with >20 programs is a representation
feature. Two cheap probes were run against the two clusters that looked closest
to a local fix.

## 1. A named refusal for an index read on a `do ... end` block call

`test_bundle_hash`, `test_issue_3235`, `test_string_range_walk_upto` all fail
with `expecting token ')', not '['` because the emitter writes
`(...) do ... end["x"]?`. The docs already record that *parenthesizing* parses
but was measured to build divergent programs (Float#round's sign, a hang), so a
named refusal is the honest cap.

Implementing it as `cr_node_is_blockcall(g, c->recv)` in `cr_emit_index_call`
converted all three to REFUSED — but the predicate also matched **56 emitted
programs, four of them baselined PASS** (`test_poly_all_class_root`,
`test_poly_map_receiver_rooted`, `test_array_dup_sort_gc`,
`test_yield_receiver_builtin_shuffle`), which would have been refused outright.
Those four clearly have a block-call receiver shape that the emitter anyway
parenthesizes (or that the analyzer desugars into a helper), so the predicate is
not the emitter's actual `do ... end` decision. Reverted. What a correct gate
needs is the same predicate `cr_emit_block` uses to choose its form, which does
not exist yet (it always writes ` do`; the parenthesizing must come from a
desugar).

## 2. Annotating a boxed poly parameter as `SpValue`

`test_array_transpose_nil` fails because `def transpose_ints(a)` is unannotated:
Crystal infers `Array(Int64) | Nil` from the call sites, while the body emits
`sp_send_any(a, "transpose")` (the boxed dispatch seam, which takes an SpValue).
Annotating such parameters ` : SpValue` in `cr_emit_param_ann` was tried, keyed
on the `poly_elems` nameset; the pin is node-keyed, so the key lookup found
nothing and the annotation did not apply. More importantly, doing it properly is
the staged `CR_POLY_BOXED` rung: the callee body needs boxed dispatch
(`CR_POLY_DISPATCH`, currently 0) or every method call on the newly-SpValue
parameter becomes a build error. Not a one-branch change; reverted.

## What this means for the next rung

Both clusters sit on the same missing piece: **a boxed-parameter/union-receiver
path** (declare the widened slot, box the call-site arguments, dispatch through
the seam inside the body). That is the `CR_POLY_BOXED`/`CR_POLY_DISPATCH` work
the source already stages. It is the largest single lever left (it covers the
sp_send_any, Hash-merge, split-on-union and boxed-store clusters, ~15 build
errors, and unblocks the poly-boundary IO trio), but it needs to be built and
measured as one rung with a full corpus run to protect the 1,083 PASSes.

Counts unchanged: **PASS 1,083**, DIFF 70, BUILDFAIL 349, REFUSED 6,435.
