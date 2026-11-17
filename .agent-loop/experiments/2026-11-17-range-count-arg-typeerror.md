# Range count-argument TypeError (iteration 12)

## Question
Iteration 11's exposure `test/range_bad_literal_argument` stops at
`(1..5).first("x")`: Crystal has no `Range#first(count : Int)` overload for a
String, and the program did not build. Does Ruby raise, and with what text —
and do the program's later `eql?`/`==` seams already agree?

## Probe (CRuby 4.0.9)
`(1..5).first("x")` -> `TypeError: no implicit conversion of String into Integer`
`(1..5).first(nil)` -> `TypeError: no implicit conversion from nil to integer`
`(1..5).first(true/false)` -> `... of true/false into Integer`
`(1..5).first(:a / [] / {} / (1..2) / Time.at(0))` -> `... of <Class> into Integer`
`(1..5).first(1.5)` -> `[1]`, `first(2.9)` -> `[1, 2]` (Float TRUNCATES, no raise)
`(1..5).last("x")`, `#take("x")`, `#each_slice("x")`, `#each_cons("x")` ->
the same `no implicit conversion of String into Integer`.
`(1..5).step("x")` -> `TypeError: String can't be coerced into Integer`;
`step(nil)` -> `nil can't be coerced into Integer`; `step(:a)` -> `:a ...`
(rendered by VALUE). `sum("x")` is a Float conversion ("invalid value for
Float()") — a different rung, not claimed.

## Emitted shapes before the change
```
(1_i64..5_i64).first("x").to_a        # generic first(n) arm
(1_i64..5_i64).tap { |t| t.each_slice("x") { ... } }   # self-return wrap
```

## Change
`cr_range_count_arg_raise()` at the top of `cr_emit_call_special` claims
`first`/`last`/`take`/`each_slice`/`each_cons` (and `step`) on a definite Range
receiver with one argument whose Ruby class is statically known
(node kind first: nil/true/false/String/Symbol/Array/Hash literal; then the
analyzer type: String/Symbol/Time/Regexp/Range/Array/Hash) and whose evaluation
is side-effect free (`cr_num_pure`), and emits the inline raise through the
existing `uses_class_render_type_error` flag. Non-numeric kinds only: a Float
TRUNCATES in Ruby and is left on the call path (a separate rung).

## Result
`test/range_bad_literal_argument` emits, builds and prints **byte-identical to
CRuby**, including the two later seams which needed no change:
`(1..5).eql?(1.0..5.0)` is `false` (the already-emitted `sp_eql`) and
`(1..5) == (1.0..5.0)` is `true` (Crystal's `Range#==` compares endpoints by
value across Int64/Float64). BUILDFAIL -> PASS.

Rejected from the same probe: `Range#sum` over a foreign seed (Float
conversion text, not NUM2LONG) and the Float count truncation (needs a
`.to_i64` on the argument, no corpus program measured for it).
