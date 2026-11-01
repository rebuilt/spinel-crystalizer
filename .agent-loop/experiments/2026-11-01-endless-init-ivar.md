# 2026-11-01 — an endless `initialize` counts as assigning its ivars (1 PASS)

## Item

`test_ivar_write_value_ptr_array` declares `@hp` and `@herd` from endless
initializers:

```ruby
class Mob
  def initialize(hp) = (@hp = hp)
end
class Herd
  def initialize = (@herd = [Mob.new(10), Mob.new(20)])
end
```

`cr_ivar_assigned_in_init` scanned only the `StatementsNode` array of
`initialize`, so an endless definition's body (a `StatementsNode` whose single
statement is a parenthesized assignment) looked "never assigned": both ivars
were declared nilable, `m.hp` answered `Int64?`, and `t += m.hp` failed with
`Int64#+ ... not (Int64 | Nil)`. Iteration 349 probed a fix for this shape but
reverted it because it moved no program at the time.

## Change

A recursive `cr_find_ivar_write` looks through the parentheses an endless body
wraps the assignment in and finds the `@name = ...` write; `cr_ivar_assigned_in_init`
uses it. The nilable-parameter half (`cr_ivar_gets_nilable_param`) got the same
recursion (`cr_ivar_nilable_write`), so a literal nil or a nil-passed parameter
inside an endless initializer still marks the slot nilable.

## Result

Manifest delta is 13 programs. `test_ivar_write_value_ptr_array`
BUILDFAIL→**PASS** (byte-identical to CRuby); the other twelve keep their
status (four PASS, two DIFF, six BUILDFAIL) with changed ivar declarations. No
baselined PASS changed status; no new DIFF. Agent gate green; ledger agree=107
refuse=19 diverge=2.

`test_valued_break_deep`, the other `Int64#+ ... not (Int64 | Nil)` program,
needs the valued-break return model instead (`once`'s `each { break ... }`
answer), not this fix.

## Conclusion

Land it. Expected at HEAD: **PASS 1,355**, BUILDFAIL 339, REFUSED 7,358.
