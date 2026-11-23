# 2026-11-23 — phase n55: a local handed to a callee that boxes the array

## Item

The largest coherent BUILDFAIL cluster in run `20261123-031454` (3 programs):
a **callee parameter annotated `Array(T)` receives the caller's boxed
`Array(SpValue)`**.

```
test/empty_array_param.rb              undefined method 'push' for Array(String)
                                       (buf = []; buf.push(v); ... collect_names(buf))
test/issue_3154.rb                     undefined method 'push' for Array(Int32)
                                       (a = []; a << 1; a << "x"; take(a); also w = []; take(w))
test/ivar_array_pushed_through_boxed_param.rb   same for Array(SpValue) vs Array(Int64)
```

## Hypothesis and probe

The emitter widens an **empty array literal at the call site** to the boxed
carrier when the callee's body stores a foreign value into its parameter
(`cr_scan_callee_store_widening` → `cr_param_store_widens_literal`, keyed by
the `cr_callee_scope` of a call whose argument is a *direct* literal).  When
the argument is a **local** — and especially a local the callee then hands to
a *third* method (`collect_names(buf)`), the analysis stops: nothing says the
local is the boxed carrier, so the callee pins `Array(String)` from its other
argument, and the widened literal disagrees.

Two probe runs (the cluster plus the eight pin/widening canaries):

| attempt | result |
|---|---|
| `cr_recv_pin_kind`: an empty-literal local also asks the *callee* push sites | `test_issue_3154` PASS, but `test_ivar_array_pushed_through_boxed_param` regressed: `push_boxed(a, x)` is answered for `ints = []; ints.push(7)` whose declaration annotation `@x.push(7)`-style evidence is STRONGER — `cr_recv_pin_kind` deliberately falls through to the literal path when the local's pin loses to the declaration ("`ints = []` + `ints.push(7)` declares `Array(Int64)`, not `Array(SpValue)`").  `cr_boxed_array_src` answering 1 there made `cr_scan_callee_store_widening` pin `Mixed#add_to` boxed against a concrete `Array(Int64)` argument. |
| keep `cr_boxed_array_src` excluding a local/array literal, add a **separate** scan that owns its own census | both targets PASS, no canary moves |

A second trap, found while writing the census: an **implied-self call** must
resolve through `comp_scope_of` + `cr_method_scope_in_chain` FIRST.  Name-only
resolution answered `Config#add_to` for the call `add_to(v)` inside
`Mixed#add_to`, so the census recorded the wrong scope and `Mixed#add_to` was
not pinned — Crystal then bound the un-widened `Config` instantiation and
`add_to(v)` failed with *wrong argument count*.

## Conclusion and design (landed)

`cr_scan_poly_array_arg_locals` (called between `cr_scan_spstr_array_params`
and `cr_scan_poly_array_params`; a separate pass keeps its own census so the
existing `cr_scan_poly_array_params` site resolution stays untouched):

1. Census of every call site (`CrPolyArgSite`: name + resolved callee scope id,
   or -1 when unresolved) of an argument that is
   - a local whose only write is an empty array literal with no pin
     (`cr_local_binds_empty_array` + `cr_local_write_is_container_elem` +
     `cr_pin_has`), or
   - an empty array literal directly.
   The site records the **element evidence** (`cr_find_pushed_elem` over the
   local's push/`<<`/`concat`/`insert`/`store`/`unshift` calls) — a foreign
   value, a pinned/widened/boxed element, or a nil-able read of a boxed
   container.
2. A local whose sites **disagree** (no `all_elem`), or whose evidence is nil
   at some callee and foreign at another, is pinned `Array(SpValue)`.
3. Every callee **parameter** whose call sites (same name + scope census, so an
   implied-self call is decided for its own class) see at least one boxed
   carrier and no concrete evidence is annotated `Array(SpValue)`.  With no
   evidence at all it asks the method's own body (`cr_param_element_written`);
   with evidence it also accepts a nil-tolerant read of the parameter.
   `cr_pin_add_scope` records the parameter.

## Measurement

- Manifest delta: exactly two rows (`test_issue_3154`,
  `test_ivar_array_pushed_through_boxed_param`), both BUILDFAIL→PASS against
  CRuby, byte-identical.
- `test_empty_array_param` stays BUILDFAIL with the **same** first error it had
  at HEAD (`Array(SpValue)` vs `Array(String)`); its remaining seam is named
  below and is the next item.
- Subset `/tmp/opencode/t3.txt` (targets + `test_array_aset_boxed_index_widens`,
  `test_array_push_stmt_ivar_set_by_name`, `test_array_push_lift_root`,
  `test_ptr_array_push_poly_value`, `test_iter_bound_evaluated_once`,
  `test_nil_extension_gap_store_object`, `test_array_concat_nil_operand`,
  `test_array_param_push_beside_user_shift`): 2 PASS → 4 PASS (the two targets,
  `test_array_push_lift_root` and `test_iter_bound_evaluated_once` hold), no
  other status move.
- `scripts/crystal_agent_gate.sh` green; `crystal_status.sh --check` PASS.

## Named next seam (the next item)

`test_empty_array_param`: `buf = []` — the empty-literal **local declaration**
emits `Array(SpValue).new` (the local now carries the box pin) while
`collect_names(buf : Array(String))` is a *concrete* parameter the analysis
must not box (its other call passes a literal `["b"]`).  The unblock is
iteration 580's rule — "an empty array literal takes the callee's own
parameter type" — extended to a local whose only write is that literal, i.e.
letting the call-site parameter type win over the pin for the *declaration*.
