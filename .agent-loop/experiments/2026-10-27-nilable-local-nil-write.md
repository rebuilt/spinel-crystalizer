# 2026-10-27 — a bare `nil` write does not register the nilable-local pin

Item: `test_bundle_classd_50` (`undefined method 'tag' for Nil`, compile-time
type `(Wrapper | Nil)`), the `undefined method 'X' for Nil` family.

## Attempt

The local is `wrapper = nil` then reassigned in a `while` loop to a
`Wrapper.for_tag(...)` call; `puts wrapper.tag.text` reads it. The
`nilable_locals` pin is what makes a receiver read assert `.not_nil!`, and its
registration requires the write's analyzer type to be concrete non-Nil
(`vt != TY_NIL`), so a bare `nil` write never registers. The registration was
extended to register on a `NilNode` write.

## Result

Measured: the emitted read is still `wrapper.tag()` — no `.not_nil!` — so the
pin is not reaching the read. The nil write is a TOP-LEVEL statement, and the
registration site patched here is the statement emitter for method/block bodies;
the top-level path does not run it. (The alternative, making the *second* write
register, fails too: its analyzer type is poly, which the registration excludes
by design — a poly value is boxed and reads dispatch.) Reverted.

## Conclusion

The `Nil`-receiver family needs the pin registered for top-level locals
(`cr_emit_stmts`'s top-level path) and/or a nilable-poly representation. That is
a wiring fix with a broad blast radius; measure it against the manifest before
attempting.

Tree clean; fast gate green; counts unchanged (947 / 307 / 6,613 expected).
