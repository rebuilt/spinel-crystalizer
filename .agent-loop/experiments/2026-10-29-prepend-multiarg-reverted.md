# `String#prepend` multi-arg: measured, reverted (no source change)

Date: 2026-10-29 (iteration 254)
Frontier item: the refusal survey's `prepend` bucket (4 sole-obstacle programs)
and its `include`/`strip!` neighbours.

## What was built

`String#prepend` is in the SpStr mutator set only for one argument
(`SpStr#prepend(other)` in the runtime); the call `s.prepend(a, b)` therefore
failed. The probe implemented: `prepend` in `cr_spstr_mutator`, paren
transparency in `cr_read_is_spstr` (`(s).prepend(...)`), and a conditionally
emitted variadic reopen

```crystal
class SpStr
  def prepend(*others) : self
    s = @io.to_s
    @io.clear; others.each { |o| @io << o.to_s }; @io << s
    self
  end
end
```

(only when a 2+ argument call was emitted, so single-argument calls keep the
class's own method). A standalone probe matched CRuby
(`s.prepend("1", "2")` → `"12a"`, the parenthesised receiver works, chaining
works).

## Why it was reverted

The manifest delta was ONE program, and it moved the wrong way:

```
test_yield_string_mutator_tail   REFUSED -> BUILDFAIL   (its next gap)
```

The other three `prepend` programs cannot pass with this piece:

- `test_string_prepend_operand_order` advances to `LocalVariableOperatorWriteNode`
  (a different, unrelated gap);
- `test_issue_3339_zero_arg_string_mutators` needs the FROZEN-LITERAL model
  (`"hello".prepend` must raise FrozenError in Ruby 4.0, while `+"hello"` works);
- `test_typed_unshift_arg_order` is an Array `prepend` (already `unshift`).

A REFUSED→BUILDFAIL conversion with no PASS is M3 debt, so the change was
reverted. The pieces are recorded here for a future rung that also lands the
frozen-literal or operator-write half.

## Neighbours checked in the same survey

- `include` (4): all are TOP-LEVEL `include M` (Ruby's `main.include` puts M's
  methods/constants on Object). Crystal's `Math` is a module of `self.` methods,
  so `class Object; include Math; end` would not expose bare `sqrt`/`PI`; the
  translation needs a per-method forward table, not an include.
- `strip!` (5): all are `split`-element mutations (`x.strip!` on an Array of
  Strings); Crystal's element is an immutable String, and the mutable-element
  (Array(SpStr)) model is the prerequisite.

No source change; the tree stays at `a1f76c20d` and the gate (--fast) is green.
