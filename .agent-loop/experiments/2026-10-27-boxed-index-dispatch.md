# 2026-10-27 — boxed `[]` dispatch and the typed-boundary unbox

Item: the boxed `[]` gap (`test_ivar_recv_before_boxed_index_user_brackets`).

## Three measured pieces

1. **Arm generation**: the per-class `sp_send` arms for user METHODS were gated
   on `CR_POLY_DISPATCH || CR_POLY_LOCALS` (both off), so a class's own `[]` had
   no arm. Collecting `[]`/`[]=` regardless (and emitting the arms block
   whenever such a scope exists) gives
   `when "[]" then sp_box(self.[](sp_unbox_sym(args[0])))` ✓.
2. **Self-escaping initialize**: the boxed ivar is only declared with
   `cr_ivar_init_self_escape` (a write mentioning `self` ⇒ `T?`); without it
   Crystal refuses the initialize.
3. **Call site**: the index read on a boxed value emits `SpBox#[](i)` (which
   answers Array/Hash only) instead of dispatching; a `sp_send_any1(recv, "[]",
   arg)` arm fixes that.

With all three the program builds; it then fails at the OUTER index:
`@data[@lut[:x]]` — `@data` is `Array(Int64)` and `@lut[:x]` is now an `SpValue`,
which Crystal cannot use as an index (`Array(Int64)#[]` wants Int). The dispatch
result needs unboxing at the typed use site — the general "unbox at a typed
boundary" seam (the same one that makes boxed values a family of follow-ups).

## Conclusion

Boxing a user object that answers `[]` needs, beyond the arms, a typed-boundary
unbox for the *result*. Three separate small changes were measured and reverted
as a group; the arm generator + the call-site dispatch are ready, the unbox is
the remaining piece.

Tree clean; fast gate green; counts unchanged (974 / 311 / 6,581 expected).

## Fourth measurement (iteration 141)

With the typed-boundary unbox in place the program BUILDS and reaches the
runtime: `sp_box_send(SpBox(Idx), "[]", …)` raises "undefined method '[]' for an
instance of SpBox(Idx)". So there are TWO arm generators, and only the in-class
`sp_send` one got the `[]` arm:

- `SpBox#sp_send` calls the TOP-LEVEL `sp_box_send(v : SpBox(X), …)`, whose arms
  are generated separately (the `when "name" then sp_box(v.val.name())` form,
  zero-argument only, from `ci->readers`/`ci->writers`);
- the in-class `sp_send` arms (the args-aware one I extended) are a different,
  `CR_POLY_DISPATCH`-gated path.

So the `[]` arm has to be added to the TOP-LEVEL `sp_box_send` generator, with
argument unboxing — that is the remaining piece. Reverted (the four changes are
inert without it).

Next: extend the top-level `sp_box_send` generator with args-aware arms for the
class's own `[]`/`[]=` (and reuse the param-type unboxing already written for the
in-class arms).

## Fifth measurement (iteration 142)

Added the args-aware `[]` arm to the TOP-LEVEL `sp_box_send` generator: a scan of
the class's scopes for a one-parameter `[]`, a prefix
`if name == "[]" && args.size == 1 ... end` before the zero-argument guard, and
`if (!narms && !br_ok) return;`. The emitter built, but **`bin/spinel` then
SEGFAULTED** on the target program (before this change it printed a refusal or a
build error) — so the scan reads something unsafe (`nt_type`/`scope_local` on a
node that is null, or a scope whose `def_node` is -1 in a class the loop reaches).

Reverted immediately; `bin/spinel` is healthy again. The next attempt must:
1. run the emit-only step (no crystal build) on the target after each edit;
2. guard the scan with `sc2->def_node >= 0` BEFORE `nt_ref`, and skip scopes whose
   class_id is not the emitter's class (including inherited ones);
3. print the arm count/param type under a debug env var before emitting.

## Sixth measurement (iteration 143): the segfault cause found

The crash was NOT in the scope scan: with a debug dump it printed
`DBG cls=Idx cidx=0 nscopes=7` and `DBG [] pt=8` (the Symbol parameter), then
died. `Idx` has NO readers and no other zero-argument method, so `narms == 0`
and the `body` buffer the generator later formats is `NULL` — the emitter
dereferenced it.

Fix measured: when `narms == 0` but an index arm exists, emit the methods'
fallback raise directly and return (no empty `case`). With that the emitter no
longer crashes and the program gets past the arm generation.

Remaining: the emitter's index READ arm needs the `sp_unbox_i` wrap for a boxed
index; the exact source text of that arm differs from the anchor used in this
session's patch scripts, so the four ready pieces still need a careful edit.
Reverted; emitter healthy (emit rc=0); fast gate green.

## Seventh measurement (iteration 144): the arm fires; the Symbol unbox is broken

After the `narms == 0` reordering the top-level `[]` arm is emitted and the boxed
index reaches the runtime. The next failure is in the runtime helper:

```
def sp_unbox_sym(v : SpValue) : Symbol
  raw = v.raw
  raw.is_a?(Symbol) ? raw : raw.to_s.to_sym   # String#to_sym does not exist
end
```

Crystal has no `String#to_sym` (the backend refuses it by name, iteration 94);
the helper only compiles when it is INSTANTIATED, and this rung is the first call
that instantiates it, so the branch with `to_sym` is now compiled and fails.

So the last piece is a runtime change: `sp_unbox_sym` must raise Ruby's TypeError
for a non-Symbol raw instead of interning a String. That is a runtime edit (all
emitted hashes move), so it needs the driver's full corpus run, exactly like the
`<<` arm at iteration 136.

Everything else in the rung is now proven: the top-level `[]` arm (with the
`narms == 0` fallback), the typed-boundary unbox, the call-site dispatch, the
self-escape nilable declaration, and the in-class arm collection. Reverted for
the runtime-edit reason; emitter healthy.

## Eighth measurement (iteration 145): the emitter pieces work; the helper needs a container fallback

With the top-level `[]` arm, the typed-boundary unbox, the `sp_send_any1` call and
the self-escape nilable declaration applied **without any runtime edit**, the
target program PASSES and `test_ivar_recv_before_boxed_index_user_brackets` is
REFUSED → PASS.

The manifest sweep (17 programs) then shows two regressions that block landing:

- `test_poly_slot_typed_array_read` PASS → (BUILDFAIL, then DIFF once the
  receiver is asserted): the slot is POLY (so `cr_node_is_spvalue` is true and the
  read dispatches), but the run-time value is an `Array(Int64)`; `sp_send_any1`
  sees a non-`SpObject` raw and raises ArgumentError where Ruby indexes the array.
- `test_poly_hash_index_dispatch` REFUSED → DIFF (same shape, hash).

So `sp_send_any1` needs a CONTAINER fallback (Array/Hash/String index) — a
runtime helper change, which moves every emitted hash and needs the driver's full
corpus run. The emitter side is complete and proven by the passing target.

Reverted; emitter healthy; fast gate green.
