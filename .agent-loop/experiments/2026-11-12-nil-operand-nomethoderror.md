# Iteration 938 — the raise side, slice 2: a nilable arithmetic-operand RECEIVER raises Ruby's NoMethodError

## Hypothesis

Iteration 937 replaced the call-receiver assert (`.not_nil!`) with the gated
`sp_nil_recv(recv, "<name>")`, so a nil receiver raises
`NoMethodError: undefined method '<name>' for nil`. The same `.not_nil!` was
still emitted at the OPERAND site (`cr_emit_operand_nn_cmp`), so a nilable
value used as the RECEIVER of a binary operator raised Crystal's
NilAssertionError where CRuby raises NoMethodError with the operator's name.

## Commands and results

Reproducer `/tmp/exp/nilop/p1.rb`:

```ruby
def pick(n) = n ? nil : 2
x = pick(1)
begin
  puts x + 1
rescue => e
  puts e.class
  puts e.message
end
```

* CRuby: `NoMethodError` / `undefined method '+' for nil`.
* Before: `NilAssertionError` / `Nil assertion failed` (the emitted program was
  `puts(x.not_nil! + 1_i64)`).
* After: the emitted program is `puts(sp_nil_recv(x, "+") + 1_i64)` and the
  binary prints CRuby's two lines.

Second probe `/tmp/exp/nilop/p2.rb` checked the sibling operators:

| shape | CRuby | after |
|---|---|---|
| `x < 1` | NoMethodError `undefined method '<' for nil` | same |
| `x == 1` | `false` | `false` (no assert; equality never raises) |
| `x <=> 1` | `nil` | `nil` (not claimed: `<=>` answers a value on nil) |
| `1 + x` | TypeError `nil can't be coerced into Integer` | still NilAssertionError (the ARGUMENT side — the next slice) |

## Conclusion

The operand site takes the same helper, but only in RECEIVER position
(`cr_emit_operand_nn_recv`, reached from `cr_emit_binop_call`'s receiver
branch) and only for the operator names Ruby answers with NoMethodError on a
nil receiver: `+ - * / % ** & | ^ < > <= >=`. Equality/`===`/`<=>` are excluded
(they answer a value on nil) and so is the argument position (Ruby raises
TypeError there, not NoMethodError).

Manifest delta is exactly 38 programs; all 38 were re-run through
`scripts/crystal_corpus.sh`: 33 PASS / 3 BUILDFAIL / 2 DIFF, identical to the
baseline rows, so **0 PASS regressions and 0 new DIFF**. No corpus program
currently prints the new message (the raise-side rung's target programs still
refuse `rescue NoMethodError`), so the counts do not move; this is the second
prerequisite the parked exception-class rung requires.
