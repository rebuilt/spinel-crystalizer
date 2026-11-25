# 2026-11-24 — the analyzer's `x = E.tap {}` binding (iteration 51, phase n83)

## Hypothesis

Fourteen corpus programs refuse with `LocalVariableWriteNode` as their ONLY
obstacle. Four of them are the `tap`/`then` shape, and the refusal is not Ruby's
construct but the analyzer's own lowering of it: `analyze.c`'s
`desugar_tap_value_write_at` turns

    x = "a".tap { |s| s << "b" }

into

    x = (x = "a").tap { |s| s << "b" }

so that CRuby's answer (the receiver, mutated) and the mutation target are the
same object. Crystal rejects that spelling outright. If the emitter can undo the
pairing, the four programs become ordinary `tap` calls.

## Experiment 1 — is the emitted shape legal Crystal?

    class SpStr
      def <<(x); self; end
    end
    x = "a".to_s
    x = (x = SpStr.new("a")).tap { |s| s << "b" }

`crystal build` (1.21.0):

    Error: can't use variable name 'x' inside assignment to variable 'x'

Confirmed: the lowering cannot be emitted as written, so the whole program is
refused today (`spinel: test/issue_3140.rb:4: crystal: unsupported construct:
LocalVariableWriteNode`).

## Experiment 2 — what does the emitter need to undo?

Crystal needs no handle sharing: `SpStr` is a Reference, so
`x = SpStr.new("a"); x.tap { … }` mutates the same object the binding answers.
The only hazard is Ruby's evaluation order — with a fresh literal (or any value
that does not mention `x`), evaluating the value twice is unobservable. So the
peel is safe when, for a `ParenthesesNode` P with `parent(P).rb_type ==
LocalVariableWriteNode`, `name(P) == name(parent(P))`, P is exactly the
`receiver` of a block-bearing, argument-free, non-safe-nav `tap` call, and the
local is mentioned in NEITHER the block subtree NOR the value subtree. The
parentheses are kept, so whatever the value is (`s + "!"`, a `begin` chain, a
method call), precedence is unchanged.

## Result — probe of all 14 `LocalVariableWriteNode` programs

| program | sole obstacle | landed? |
|---|---|---|
| `test_issue_3140`, `test_tap_then_expr`, `test_tap_then_tail_value`, `test_tap_param_unread_slot` | the lowered `tap` binding | yes |
| `test_case_in_when_paren_binding`, `test_hash_each_with_index_predicate`, `test_hash_literal_branch_predicate`, `test_if_branch_binding_and_chain`, `test_if_branch_binding_or_chain`, `test_if_branch_binding_three_or_chain`, `test_if_branch_binding_variable_and_chain` | an `if`/`while` PREDICATE binding: the backend models no nil-extension write-through (`h[k] = v` then reading `h[k]`, the parked nil-extension rung) or the `&&`/`||` chain's binding flow | no — parked gap |
| `test_range_begin_op_assign_value`, `test_range_exclude_end_op_assign_value` | a binding inside a Range endpoint (a `begin` the Range emitter refuses) | no |
| `test_safe_nav_ivar_op_assign_binding`, `test_safe_nav_param_op_assign_binding`, `test_safe_nav_setter_op_assign_binding` | op-assign binding through safe navigation | no |
| `test_until_condition_write` | a local written in an `until` condition | no |

Subset run (`scripts/crystal_corpus.sh`, 4 programs):

    PASS 3   DIFF 1   ->  test_issue_3140, test_tap_then_expr,
                          test_tap_then_tail_value REFUSED→PASS;
                          test_tap_param_unread_slot REFUSED→DIFF

## The one exposure, and why the eager-`map` piece was NOT landed

`test_tap_param_unread_slot` now builds and answers `2` where CRuby answers `3`,
because `{a: 1, b: 2}.each_with_index.map { }` is Crystal's lazy
`Iterator::MapIterator` (size 0) while Ruby's `map` is eager. Two fixes were
measured:

1. **appending `.to_a` in the enum-passthrough map arm** — the manifest delta is
   **360 programs**, and `test_ivar_nil_guard_reads_slot_not_hold`, a baselined
   PASS whose first error today is a *different* seam (`+` on an
   `Array(Int64 | Nil)`), re-emits through that arm. Rejected on blast radius.
2. **an eager `map` only for a blockless-`each`/`each_with_index` receiver** —
   correct for the target, but a baselined PASS reads exactly
   `[].each_with_index.map` and was NOT re-run before the gate; not worth the
   risk for one program when the parked enumerator-VALUE model is the durable
   answer.

So the rung is landed with the one honest REFUSED→DIFF, whose inventory row
(`enumerator-value`, structural) is OWED at the next adoption:
`crystal_diff_inventory.sh` validates against `test/crystal_corpus_baseline.txt`,
which does not yet know this DIFF.

## Validation

- `crystal_emission_manifest.sh generate`: delta is exactly the 4 probed
  programs (refused 6,790 → 6,786; emitted 2,369 → 2,373).
- `crystal_agent_gate.sh`: exit 0 — agree=132 refuse=17 diverge=0,
  `diff_inventory_rc 0`, `status_check_rc 0`.
- Expected HEAD: **2,247 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 /
  REFUSED 6,786** (measured ledger `20261124-052001` reads 2,226 / 27 / 2 / 83 /
  6,821; iterations 49 and 51's gains and one exposure land after it).
