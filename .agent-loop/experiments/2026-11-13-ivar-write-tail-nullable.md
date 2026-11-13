# 2026-11-13 — `test/ivar_write_tail_nullable_number` (two-piece nilable-flow rung)

## Hypothesis

The program (`test/ivar_write_tail_nullable_number.rb`) fails to build for one
reason and then crashes for one more:

1. `Bus#peek`'s tail is `@data = if addr < 0x0800 then @ram.peek(addr) elsif
   addr < 0x1800 then @data end` — an `if` with no `else` is `Int64 | Nil`,
   while the class declares `@data : Int64`. `Bus#level` has the same shape
   (`@level = on ? 1.5 : nil`). The nilable-ivar rule at the class DECLARATION
   site computes `nilable` from `cr_ivar_gets_nilable_param` (INITIALIZE only)
   plus `cr_ivar_assigned_in_init`, so a maybe-nil write in any other method is
   missed.
2. With both declarations widened the program crashes `Index out of bounds (IndexError)`
   at `@cells[addr]` where Ruby answers nil.

## Commands and results

```
bin/spinel --target crystal test/ivar_write_tail_nullable_number.rb -S > prog.cr
# hand-patch a:  @data : Int64  ->  @data : Int64?
crystal build --release -o prog.bin prog.cr
  Error: instance variable '@level' of Bus must be Float64, not (Float64 | Nil)
      (Bus#level's `on ? 1.5 : nil` is the SAME missed rule)
# hand-patch b:  @level : Float64 -> @level : Float64?
crystal build --release -o prog.bin prog.cr     # builds
./prog.bin   ->  2 / Unhandled exception: Index out of bounds (IndexError) ...
ruby ...     ->  2 / nil / nil / nil / 1.5 / nil / "got 1" / "none"
```

So piece 1 needs the maybe-nil write rule over EVERY def body of the class (not
just `initialize`), and piece 2 needs `cr_store_target_nilable` to see the read
through the conditional-branch chain.

## Conclusions

- `cr_ivar_nilable_write` already answers 1 for both values (`IfNode` with a
  missing/`nil` branch is `cr_value_may_nil_static == 1`); it just has to be run
  over the class's other defs. `cr_value_may_nil_static` is tight (a literal
  nil or an `If`/`Unless` with a nil-able branch), so the write side of the
  widening is exact: such a write really does put nil in the slot, and Crystal
  rejects the class until the declaration says `T?`.
- Registering the ivar in `nilable_ivars` in a PRE-SCAN (before class emission)
  is the one-place fix: the declaration site already honours that set
  (`if (nameset_has(&g->nilable_ivars, nk)) nilable = 1;`) and so does
  `cr_store_target_nilable`, so pieces 1 and 2 agree by construction.
- Piece 2: the read `@ram.peek(addr)` is `Memory#peek`'s TAIL (iteration 891's
  `cr_scope_tail_read_nil_ok` already gates on that), but its parent chain is
  `StatementsNode -> IfNode -> InstanceVariableWriteNode`, and
  `cr_store_target_nilable` only looked at the immediate parent. Walking up
  through `StatementsNode`/`IfNode`/`UnlessNode`/`ElseNode`/`ParenthesesNode`
  (max 6 hops) until an ivar/local write is the tight fix: a read handed to a
  call or returned hits a node kind outside that set and keeps the concrete
  `[]`.

## Disproved / corrected

The widening is NOT sound on the write alone — the READ side has to accept nil.
The first version (every maybe-nil write in any method) turned the baselined
PASS `test/poly_string_at_path_slot` PASS→BUILDFAIL: its `@path` nil write is in
`forget`, a method the program never calls (so Crystal never typed it and the
program built with `@path : String`), while the CALLED sites
`File.open(@path, "w")` reject `String | Nil` once the declaration is `String?`.
The landed version therefore also requires `cr_ivar_reads_accept_nil`: no read,
a read stored back into a nilable slot, a nil/equality test, a print argument,
or a receiver read (the emitter asserts it). That gate makes the target pass and
keeps `test_poly_string_at_path_slot` PASS; the full-corpus manifest delta is
then exactly the target plus its already-DIFF sibling.

A second measured correction: `cr_scope_tail_read_nil_ok`'s same-leaf
resolution handed `Bus#describe`'s bare `peek(addr)` back as `Memory#peek`, so
the tail read demanded a nilable slot from a call site that never reads it. A
receiverless call is now counted only when the call sits in the tail scope's own
class chain (self dispatch).
