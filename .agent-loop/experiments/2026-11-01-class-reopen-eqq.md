# A program's own `Class#===` decides every class test

Date: 2026-11-01 (iteration 456). Frontier: the fixable DIFF row
`test_static_class_test_on_array_class_eqq`.

## Question

```ruby
class Class
  def ===(other) = true
end

def kinds(a)
  r = []
  r << (Hash === a ? "hash" : "not hash")     # every test answers TRUE in Ruby
  r << (Array === a ? "array" : "not array")
  r << (Integer === a ? "integer" : "not integer")
  r << (Enumerable === a ? "enumerable" : "not enumerable")
  r
end
```

CRuby calls the program's `Class#===` for every `K === v`, so all four answers
are true and `puts "unless ran" unless Integer === a` never runs. The emitted
program folded `Hash === a`/`Array === a`/`Integer === a` to `a.is_a?(Hash)`
etc. (the narrowing fold from the `Klass === x` rung), so two of them answered
false and the `unless` line printed.

## Measurement

The emitted program carried both spellings: the targeted folds
(`a.is_a?(Hash)`, `a.is_a?(Int)`) and, for `Enumerable === a`,
`Enumerable.===(a)` — and the reopening itself as

```crystal
module Class__reopen
def ===(other)
  true
end
end
```

so the method exists but nothing could call it (a module's instance method has
no receiver in this backend).

## Implementation

- The `Class__reopen` module is emitted with `extend self`, which makes its
  instance methods callable as module functions (the module is never
  instantiated — a Class value has no instance form here).
- Before the static `===` folds, a `K === v` whose receiver is a class constant
  and whose program defines `Class#===` (found through
  `comp_method_in_chain` on the reopening) is emitted as
  `Class__reopen.===((v))`, with the operand read nil-tolerantly (Ruby's `===`
  never raises on nil).

## Result

Manifest delta is exactly 1 program. The targeted run gives
`test_static_class_test_on_array_class_eqq` DIFF→**PASS**, byte-identical to
CRuby (all three output lines, including the suppressed `unless` line). No PASS
regression, no new DIFF. Gate green (inventory unchanged -- the row stays until
the next full run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,397**, DIFF **93** (3 fixable), BUILDFAIL 320,
REFUSED 7,347.
