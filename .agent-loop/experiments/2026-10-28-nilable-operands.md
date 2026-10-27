# 2026-10-28 — nilable operands assert where Ruby would fail

- Date: 2026-10-28 (driver iteration 39 / loop 80)
- Item: `undefined method '+' for Nil (Int32 | Nil)` cluster
  (`test_bundle_misc_c_31`, `test_sleep_return_value`, `test_valued_break_deep`,
  `test_while_tail_return_type`).
- Probe: `slash = p.rindex("/")` — a local bound to a call whose Crystal result is
  `Int32?` while the analyzer typed it Int; used as `slash + 1` (a binop operand,
  not a receiver, so the iteration-70 receiver assertion did not apply).

## Change

- `cr_value_maybe_nil` now also names Ruby's nil-on-miss finders: `index`,
  `rindex`, `find_index`, `find`, `detect` (alongside `match`/`gets`/`fetch`), so
  a local bound to one is registered in `nilable_locals`.
- New `cr_emit_operand_nn`: the generic binop emission uses it for both sides so
  a nilable ivar/local operand asserts `.not_nil!` — the same failure Ruby gives
  at that use. A nil-TEST comparison (`x == nil`, `nil == x`, `<=> nil`) is
  excluded: asserting there would break the very guard the program uses. That
  bug was caught immediately: `if slash == nil` emitted `slash.not_nil! == nil`
  and crashed the nil branch.

## Result

```
test_bundle_misc_c_31  BUILDFAIL -> PASS
```

Manifest changed for 7 programs; all re-run — the 3 baselined PASSes among them
stay PASS, the other 3 stay BUILDFAIL (their nilable values come from a
while-body/return, not a named finder). Expected corpus: **PASS 918, DIFF 72,
BUILDFAIL 344, REFUSED 6,603**.
