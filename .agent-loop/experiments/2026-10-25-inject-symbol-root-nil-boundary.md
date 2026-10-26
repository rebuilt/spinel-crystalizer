# 2026-10-25 — `inject_symbol_root` is nil-boundary, not an empty-fold tweak

- Date: 2026-10-25 (iteration 32)
- Corpus key: `test_inject_symbol_root` (core-semantics / fixable)
- Hypothesis: emitting `reduce?` for a seedless fold over a possibly-empty
  receiver fixes the empty answer.
- Cheapest discriminating test: prototype it and build the target.

## Evidence

Current failure: `make_empty.inject(:+)` reaches Crystal's `reduce` over an
empty array and raises `Enumerable::EmptyError`; Ruby answers nil.

Prototype: seedless symbol folds whose receiver is not a non-empty **array
literal** emit `.reduce?` (empty → nil); non-empty literals keep `reduce` so
`test_inject_symbol_to_proc`'s `inter.length` stays concrete. The target then
failed to BUILD:

```
show("inject sym", make_array().reduce?() do |a, b| ... end)
Error: expected argument #2 to 'show' to be String, not (String | Nil)
```

`show`'s parameter is typed `String` from its analyzer call sites; the nilable
fold widens the value but the backend has no boundary boxing
(`CR_POLY_BOXED` is 0), so the call cannot accept `String | Nil`. The
concrete-typed `reduce` and the nil answer are mutually exclusive without a
nilable result type at the boundary — the same rung as
`test_poly_recv_hash_dup`.

## Conclusion: reclassify structural, park in BLOCKERS

Reverted. The row is now `nil-boundary / structural`; `BLOCKERS.md` records the
unblock experiment (box one nilable fold argument at the call boundary and
annotate the parameter, then measure the `inject*`/`reduce*` subset). No source
changed.
