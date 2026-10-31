# Iteration 361: a foreign store widens a non-empty array literal (4 BUILDFAIL→PASS)

## Hypothesis

`a = [1, 2]; a.push(:x)` is BUILDFAIL today. The analyzer widens such a local
to `TY_POLY_ARRAY`, so the push arm in `cr_emit_call_special` already emits the
boxed store `sp_store_any(a, :x)` (via `tap`). But the DECLARATION wedge only
pins an EMPTY literal (`cr_empty_literal_kind` answers 0 for a non-empty one),
so `a` is emitted `[1_i64, 2_i64]` as `Array(Int64)` and the boxed store has no
overload:

```
no overload matches 'sp_store_any' with types Array(Int64), Symbol
```

The declaration and the store disagree. The fix is to make the declaration
follow the store: when a homogeneous scalar literal receives a store of a
different element kind, box the carrier (`Array(SpValue)`), exactly as the
empty-literal P21 rule does.

## Experiments

1. Crystal does not widen a literal to a union annotation:

   ```
   a001 : Array(SpValue) = [1_i64, 2_i64]
   Error: type must be Array(SpValue), not Array(Int64)
   ```

   but an explicitly boxed literal does build:
   `a001 : Array(SpValue) = [sp_box(1_i64), sp_box(2_i64)]`.

2. With only the declaration widened, the rest of
   `test/array_mutator_capture_widens.rb` still failed at
   `a004.concat([:x])` (`Pointer(Int64)#copy_from ... Pointer(Symbol)`), so the
   concat call site needed the boxed carrier too:
   `sp_concat_any(a : Array(SpValue), other : Array(T)) forall T`, a conditional
   helper (no prelude change for programs that do not use it).

3. `c005 = a005.insert(1, :x)` then answered nil, where Ruby's `Array#insert`
   answers the receiver: `sp_store_insert_any` is now declared to return the
   array (both overloads).

4. A first cut compared the whole argument kind for `concat`, which widened
   `x = [1]; x.concat(y, x, y)` (`y` is an `Array(Int64)` argument, not a
   foreign element) and regressed `test_concat_self_alias_snapshot`
   PASS→BUILDFAIL. The scan now compares `concat`'s ARGUMENT ELEMENT kind (from
   the AST for a literal, `ty_array_elem` otherwise), skips `insert`'s index
   argument, and keeps the direct kind comparison for
   `unshift`/`push`/`<<`/`prepend`.

## Result

Manifest delta is 47 programs. A targeted corpus run over exactly those 47
gives four BUILDFAIL→PASS and **zero regressions**:

- `test_array_mutator_capture_widens`
- `test_hash_eq_empty_literal`
- `test_int_array_foreign_values`
- `test_local_rebind_after_self_returning_mutator`

`test_concat_self_alias_snapshot` is back to its baseline PASS (it drops out of
the manifest delta once the scan compares element kinds). No new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A non-empty array literal is widened to the boxed carrier when a later store
names a foreign scalar element, which makes the store arm's existing
`sp_store_any`/`sp_store_insert_any`/`sp_concat_any` spelling legal. Expected at
HEAD: PASS 1,248, DIFF 66, BUILDFAIL 309, REFUSED 6,314.
