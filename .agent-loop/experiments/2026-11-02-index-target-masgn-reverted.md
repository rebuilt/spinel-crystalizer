# 2026-11-02 — index-target multiple assignment: measured and REVERTED (no change)

Iteration 503. Frontier item: the rest of the `multi-assign with a non-local
target` bucket — the INDEX-target shape, which three `require`/`load` word tests
share:

    r = [+"q"]
    r[0], r[1] = +"ab", +"cd"
    r[0] << "z"
    p r                        # ["abz", "cd!"]

## What was built (and why it could not land)

Ruby evaluates every RHS value, then assigns left to right. The arm emitted a
temp per RHS value and then a native store per target
(`r[0_i64] = __spmi0`). Two implementation notes for a later attempt:

- a nested/index target has no enum kind in the analyzer's node table; the Prism
  type string (`IndexTargetNode`) is the handle;
- an IndexTargetNode's `arguments` field is the **ArgumentsNode**, not the
  argument list, so the index is `nt_arr(target's arguments, "arguments")`.

Measured result: all three programs built and then **DIFFed** — the emitted
`r[1_i64] = ...` raises Crystal's `IndexError` (`Index out of bounds`) because
**Crystal's `Array#[]=` does not append at index == size**, while Ruby's store
grows the array (and pads with nils when the index is past the end).

## Why a grow helper is not a fix here

`sp_arr_aset_grow(a, i, v)` could append for `i == a.size`, but Ruby also pads
`i > a.size` with nils, and a concrete `Array(T)` cannot hold them: the padded
store is exactly the parked **nil-extension** rung (the same representation gap
as `array_gap_is_nil`, `test_int_elem_operand_order` and
`test_loop_bounded_index_read` in BLOCKERS). A helper that appends but raises past
the end would turn three REFUSED programs into DIFFs for the padding case, which
the contract forbids. Reverted; the three programs keep their named refusal.

## Result

No source change. Tree back at HEAD; the build and manifest check are green
(1856 emitted / 7303 refused at HEAD, iteration 502).

Counts unchanged: **PASS 1,449**, DIFF **90**, BUILDFAIL **316**, REFUSED
**7,302**.
