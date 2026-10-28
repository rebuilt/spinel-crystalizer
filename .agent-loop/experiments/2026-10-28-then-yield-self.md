# 2026-10-28 — `then` / `yield_self` (+5 PASS)

## Shape

Ruby's `then` / `yield_self` pass the receiver to the block and answer the
**block's value**; Crystal's `tap` answers the receiver. Both were in the blanket
refusal list. A conditionally appended helper spells the difference:

```crystal
def sp_then(x : T, &block : T -> U) : U forall T, U
  yield x
end
```

(`forall T, U` needs `x : T` on the parameter — with an unrestricted `x` Crystal
answers "undefined constant T".)

The arm refuses two shapes instead of emitting them:

- **blockless** `then`/`yield_self` (Ruby answers an Enumerator, which the
  backend models eagerly and only for materialized iterators);
- `then` on a **bare empty container literal** (`{}.then { |h| h[[]] }`): the
  block body is what types the literal, and that inference does not reach a
  literal behind a call. Emitting it made `test_empty_hash_key_through_tap` a
  REFUSED→DIFF (the binary produced no output), so it stays refused.

## Measured

The scanned candidate set (8 programs whose only reason mentions `then`, which
the first scan over-matched — several are `tap`/`Thread#value` programs):

| verdict | count |
|---|---|
| PASS | **5** |
| REFUSED | 3 |
| BUILDFAIL / DIFF | 0 |

Newly PASS (all were REFUSED): `next_in_inner_loop_keeps_outer_value`,
`nil_receiver_tap_then`, `tap_void_receiver`, `then_block_always_breaks`,
`yield_tail_tap_value`. No baselined-PASS program contains `.then` or
`.yield_self` (checked over the whole PASS key set), and the manifest diff is
those 5 programs only.

Expected adopted-relative counts: **PASS 1,033**, DIFF 71, BUILDFAIL 316,
REFUSED 6,524.
