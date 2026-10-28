# 2026-10-28 — `SpStr#equal?` (+2 PASS), and three measured dead ends on the way

## Landed: identity on the mutable-String wrapper

Two programs (`test_int_element_alias_not_string`, `test_string_alias_out_of_container`)
failed with `undefined method 'equal?' for SpStr`: the `equal?` arm from
iteration 172 declines a boxed receiver (`cr_node_is_spvalue`), so these calls
emitted natively and Crystal has no `SpStr#equal?`.

`SpStr` (the mutable-String wrapper in `CR_RUNTIME`) now carries Ruby's identity
predicate:

```crystal
def equal?(other : SpStr) : Bool
  same?(other)
end
def equal?(other) : Bool
  false
end
```

The wrapper *is* the mutable String's identity, so `same?` is exactly Ruby's
answer, and a non-`SpStr` operand is never the same object. Both programs
**PASS**. Measured over the 320-program BUILDFAIL list: **8 PASS / 0 DIFF /
6 REFUSED / 306 BUILDFAIL**.

Because `CR_RUNTIME` is emitted into every program, the manifest moves
**wholesale by construction**: exactly 1,399 hash lines change and no program's
status flips (1,399 insertions / 1,399 deletions in
`test/crystal_emission_manifest.txt`, emitted count unchanged). This is the same
trade iteration 166 recorded for an always-emitted helper.

A conditionally emitted alternative was tried first and does **not** work:
reopening `class SpStr` inside the `uses_ident` helper block leaves the emitted
call site untouched, because the `equal?` arm never fires for these receivers
(`cr_node_is_spvalue` is true, `cr_value_is_spstr` is false on them), so the
native `equal?` is still what gets emitted.

## Three measured dead ends (recorded so they are not retried)

1. **`(Int64 | String)` / `(String | Nil)` String methods** (`sub`, `split`; 7
   programs). `v.split(nil)` on a poly local emits the native call and Crystal
   rejects `Int64#split`. The fix needs a run-time String dispatch
   (`v.is_a?(String) ? op(v) : raise NoMethodError`) and an "emitted type is a
   union" fact; the analyzer's type here is String while the *emitted* value is
   the union from `pick`'s two return paths. That is BLOCKERS #22 territory
   (twice reverted), not a call-arm tweak.
2. **Multi-argument `push` on a boxed carrier** (`test_push_widens_through_boxed_and_sequence`).
   The store arm emits `sp_store_any(recv, a, b)` (three arguments) for
   `push(a, b)`, which does not exist. A `tap` fold fixes the arity but the
   program then fails on `sp_store_any(Array(Int64), Array(Int64))` — the
   receiver's emitted type is concrete while the analyzer says poly, i.e. the
   same container-widening rung. Reverted.
3. **`sp_send_any` with a non-SpValue receiver** (`test_array_transpose_nil`,
   `test_poly_splice_param_widens_caller`). The arm requires
   `cr_node_is_spvalue`, which is true here, but the emitted parameter was
   specialized to `Array(Int64)` from its call sites, so the value is not an
   `SpValue`. Same root: the emitted type is narrower than the analyzer's.

Expected adopted-relative counts: **PASS 1,020**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536.
