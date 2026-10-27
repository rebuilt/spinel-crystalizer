# 2026-10-27 — self-escaping initialize + boxed `[]` dispatch

Item: `test_ivar_recv_before_boxed_index_user_brackets` (the last of the
boxed-ivar follow-ups with a clean shape).

## Measurement

`@lut = sp_box(Idx.new(self))` fails Crystal's ivar-initialisation proof because
`self` escapes (iteration 130). Declaring the ivar nilable when a write mentions
`self` (`cr_ivar_init_self_escape`) fixes the build — the manifest moves exactly
2 programs — but the program then raises inside `SpBox#[](i)`
("undefined method '[]'"): the boxed value is an `Idx` (a user struct), and
`SpBox#[]` only answers for Array/Hash/Tuple. A user class's `[]` is NOT among
the generated `sp_box_send` arms (they cover attr readers), so the index has no
dispatch.

## Conclusion

Boxing a user object that answers `[]` needs those arms generated as well — a
separate rung (the arm generator's method list), not a nilable declaration. The
self-escape change is inert without it (2 programs, both still failing), so it
was reverted.

Tree clean; fast gate green; counts unchanged (972 / 312 / 6,582 expected).
