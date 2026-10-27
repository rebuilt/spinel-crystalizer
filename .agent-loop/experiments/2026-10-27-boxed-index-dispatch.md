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
