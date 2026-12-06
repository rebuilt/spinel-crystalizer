# 2026-12-05 — the blockless-map rung, interrupted: tree state, gate redness, and the plan that was mid-flight

## 1. The HANDOFF's gate-RED was a stale binary, not an emission change

`18fc9c656` reverted the n287 WIP, but `make` was a no-op during the driver's
gate because `bin/spinel` was already newer than the reverted
`src/codegen_crystal.c`, so the gate hashed programs emitted by the WIP
binary. `make -j bin/spinel` and the same gate is green:

    PASS (9159 programs, 2853 emitted, 6306 refused)

Nothing was lost or needs restoring at `18fc9c656` / `d52308525`. Related
hazard worth remembering: `scripts/crystal_corpus_delta.sh` calls
`crystal_emission_manifest.sh generate`, so a delta run taken while a
half-finished binary is in place rewrites the committed manifest with that
binary's hashes.

## 2. Two loop writers are live in this working tree — this turn landed nothing

Two `scripts/agent_loop.sh` drivers are running (children 2h24m and 55m old at
the time of writing) and both logged an `iter002` session five minutes apart:
`.agent-loop/logs/20261205-205936-iter002.log` and
`.agent-loop/logs/20261205-210413-iter002.log`. HEAD moved from
`18fc9c656` to `d52308525` mid-turn and `src/codegen_crystal.c` was reset
under the running session: a ~250-line in-progress edit (field, classifier,
two call arms, the `.class` fold, the gated prelude) vanished, leaving only a
4-line field addition, which this note's turn reverted. The tree is clean at
`d52308525`.

Consequence for the loop: with two writers, `git status` is not a reliable
signal and an edit can be lost between two tool calls. The item below is
therefore still open, and the next attempt should re-check
`ps -eo etime,cmd | grep agent_loop.sh` (expect one driver) before editing.

## 3. Measured while the edit was live (harness: /tmp/opencode/n288)

- Crystal rejects a blockless collection call even where its value is unused:
  `h[:k].map()` and `__enum_src_122.select()` are both
  `'Array(Int64)#map' is expected to be invoked with a block`. So the value
  position cannot be left to Crystal at all — the emitter must answer the
  Enumerator.
- The analyzer rewrites a block-bearing `select` on a call receiver into
  `(__enum_src_122 = h[:k]` … `__enum_src_122.select { … })`, so a source gate
  that follows a local's single write sees the real receiver through
  `__enum_src_N` — and `{ k: [3, 1], m: [true, nil] }` emits as a Symbol-keyed
  `NK_HashNode` (`h = { :k => [3_i64, 1_i64] }`), so the assoc list read with
  `nt_arr(…, "elements")` + `nt_ref(el, "value")` is what classifies `h[:k]`.
- Receiver classifier that worked on the target's shapes (bits: bit0 Array or
  Hash, bit1 String/Range/Symbol so the carrier can be `SpEnumV(SpStr)`; 0 =
  keep the named refusal): peel a parenthesised sequence; an Array/Hash
  literal classifies when EVERY element (assoc value) classifies; a local/ivar
  read uses its analyzer kind when that kind is already a container and
  otherwise follows `cr_local_single_write_value`; an `if` ORs its branches;
  a one-argument `[]` over a literal container classifies from the literal's
  values; a bare call peels to its receiver only for `to_a`/`to_h`.

## 4. The plan to finish (anchors at d52308525)

1. `int uses_enum_value;` beside `uses_index_enum` (~line 1330).
2. The classifier + `cr_call_is_enum_value` / `cr_local_binds_enum_value`
   next to `cr_blockless_enum_sel` (~line 17990).
3. `cr_emit_iter_recv` helper (temp when the receiver is not a plain local),
   used by the two new arms (~52041 and ~52082).
4. Block arm, AFTER `cr_blockless_enum_iter` and the enum-pair branches, at
   the blockless-`map` refusal (~51924):
   `sp_enum_each_op(<recv>, "name") do … end` for each/map/collect/select/
   reject/filter/find_all/each_with_index/each_with_object, gated on a
   non-container receiver kind.
5. Value arm (same site, `g->cur_ctx.value != 0`, no block, no args):
   `SpEnumV.new(<recv>, "name")` for map/collect/each/select/reject/filter/
   find_all only — names whose Enumerator's `to_a` is the receiver's own
   elements, so NOT `sort`/`sum`/`flat_map`.
6. `.class` fold: add the two predicates to the `Enumerator` fold (~55955).
7. NoMethodError/NameError declaration gate (~72204): add
   `|| g.uses_enum_value` (the helper's `raise` needs them declared when the
   program raises nothing else), and emit the prelude block near
   `if (g.uses_index_enum)` (~81009) using
   `cr_prelude_puts_recv_name(&g, &b, g.uses_enum_value, "sp_enum_ruby_name")`
   plus the `SpEnumV(S)` struct whose arms re-snapshot `__e_src` per
   iteration and `raise NoMethodError.new("NoMethodError", "undefined method
   '<op>' for <class>")` in the else.

The runtime body is byte-proven: `sp_enum_elems` / `sp_enum_each_op` /
`struct SpEnumV(S)` as written in
`/tmp/opencode/n288/sp_enumv.cr.txt`, whose patched program
(`/tmp/opencode/n288/t7.cr`) runs byte-identical to CRuby.
