# 2026-10-28 — `<=>` across kinds: Ruby answers nil, not a compile error

## Item

M3's tail. The build-failure survey's comparison family came down to one
program at HEAD (`test_issue_3081`), failing on the first line:

```ruby
p(:abc <=> "abc")     # CRuby: nil
```

emitted as `:abc <=> "abc"`, which Crystal rejects (`Symbol#<=> takes a Symbol`).

## Design

Ruby's `<=>` **never raises and never fails to compile** — for two values of
non-comparable kinds it answers `nil` (`:abc <=> "abc"` → nil, `1 <=> "x"` → nil).
When both operand kinds are known at compile time, that answer is *static*, so
the emitter folds it to the literal `nil`; pairs Crystal does compare (the same
scalar kind, two numeric kinds — Ruby compares an Integer with a Float too — or
two arrays) keep the native call.

## The over-reach that the measurement caught

The first version folded *every* non-comparable pair, which also covered object
and class kinds. Two programs then went BUILDFAIL→DIFF:

- `test_object_spaceship_default`: Ruby's `Object#<=>` answers **0** for the same
  object (nil otherwise), so `o <=> o` is 0, not nil;
- `test_class_spaceship`: `Module#<=>` is defined for classes (ancestry order, or
  nil when unrelated).

The fold is now restricted to the **scalar matrix** (numeric, String/SpStr,
Symbol, Bool); object and class kinds keep their native call exactly as before.
After that restriction neither program moves.

## Result

`test_issue_3081` **PASSes** (was BUILDFAIL) — `:abc <=> "abc"` is nil,
`[:b, :a].sort` is `[:a, :b]`, and the rest of the file already agreed.

Measured over the 320-program BUILDFAIL list: **3 PASS / 0 DIFF / 6 REFUSED /
311 BUILDFAIL** (the other PASSes are `test_hash_update_multi_arg` and
`test_sort_mixed_type_raises`).

No baselined-PASS program contains `<=>` at all (checked over the whole PASS key
set), so the fold cannot regress one. Manifest diff: exactly **1** program
(`test_issue_3081`).

Expected adopted-relative counts: **PASS 1,015**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536.
