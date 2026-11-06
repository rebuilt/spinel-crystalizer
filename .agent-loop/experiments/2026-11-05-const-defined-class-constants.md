# A literal `const_defined?` on a class constant (iteration 753, 2026-11-05)

## Item

`test_const_defined_bare_in_class_method` and `test_module_const_defined`.

## Measurement

```ruby
module Verbs
  GET = 1
  HAS_GET = const_defined?(:GET)     # true
  HAS_POST = const_defined?(:POST)   # false
  def self.get? = const_defined?(:GET)
end
class Base; A = 1; def self.a? = const_defined?(:A); end
class Sub < Base; end
p Sub.a?                            # true: inherited
```

All the names are literal Symbols; the receiver is bare/self (a class body or a
class method) or a class constant (`A.const_defined?`). Ruby answers from the
class's constants plus its ancestors and Object (default `inherit`).

## Change

`cr_const_visible(g, ci, sym, call_id)` answers yes when the leaf occurs as a
literal constant write in the class chain (through the emitted ancestors) or as
a top-level constant write/class/module declaration. Order is honoured for a
call EXECUTED IN A CLASS BODY (the write must precede it in the same body); a
call inside a method sees the finished class. `const_defined?` with a literal
Symbol/String on a bare/self receiver (query class = `g->cur_class`) or on a
class-constant receiver (the receiver's parentheses are peeled) folds to
`true`/`false`. The computed-name runtime table from iteration 751 is unchanged.

## Result

Manifest delta 2 programs, both gains, byte-identical to CRuby:

- `test_const_defined_bare_in_class_method` REFUSED→**PASS**
- `test_module_const_defined` REFUSED→**PASS**

No PASS regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32
rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,661 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,205** (the DIFF count
includes iteration 750's `test_case_when_matcher_any_subject`, row owed at
adoption).
