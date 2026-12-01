# n163 — the `Regexp` constant in a class test / `case ... when Regexp`

Item: 8 sole-obstacle programs from the n162 census, all refusing with
`the constant 'Regexp' (Crystal spells the class Regex; there is no Regexp)`.

## Census of the shapes (grep of the 8 programs)

- `Regexp === exp` — `send_local_literal_names.rb` and its `_begin`,
  `_logic`, `_rescue_modifier`, `_sequence` shapes.
- `case exp ... when Regexp then` — `send_local_literal_names_case.rb` and
  `regexp_compile_boxed_source.rb`.
- `Regexp.try_convert(v)` — `try_convert_boxed_argument.rb`.
- `Regexp.compile(...)` — `regexp_compile_boxed_source.rb` (the compile arm
  already exists for literal/computed sources).

## Probe 1: `when Regex` in Crystal (no emitter change)

```cr
x = ARGV.size > 0 ? "s" : 2
case x
when Regex
  puts "regex"
when String
  puts "string: #{x.size}"
else
  puts "other"
end
```

Builds and prints `other` for the Int32 subject: Crystal's `Regex` has the
Object#=== fallback, so `when Regex` is a legal type test on a union subject
and narrows the subject in each arm. CRuby probe: `Regexp === /x/` true,
`Regexp === "s"`/nil/2 false; `Regexp.try_convert(/x/)` `/x/`,
`Regexp.try_convert("x")` nil, and a class with `to_re` also answers nil in
CRuby 4.0.9 (`Regexp.try_convert` is a plain type test there).

## Probe 2: hand-patched emitted `.cr` for the five `===`/`case` shapes

`sed 's/Regexp/Regex/g'` is NOT a valid experiment: `Regex` is not in the
emitter's constant table, so the read is emitted as
`raise(SpNamedError.new("NameError", "uninitialized constant Regex"))` and the
program raises at run time (a `rescue` modifier then answers the wrong branch).
Instead the emitted `.cr` was patched to replace that one raise with the class
`Regex`, leaving every `Regexp.compile`/`Regexp::IGNORECASE` arm untouched:

```
perl -0pi -e 's/raise\(SpNamedError\.new\("NameError", "uninitialized constant Regex"\)\)/Regex/g'
```

Result: all six `send_local_literal_names*` programs build and are
byte-identical to CRuby 4.0.9 (`PASS`).

## Conclusion (landed)

Two spelling arms, no runtime helper:

1. the `===` constant arm maps `Regexp` to Ruby's Module#=== instance test
   `(operand).is_a?(Regex)` (guarded: no program class named `Regexp`, and a
   non-boxed operand — a boxed SpValue has no `is_a?` here);
2. a bare `Regexp` constant read whose direct parent is a `WhenNode` emits
   Crystal's `Regex` (the only position where the constant has no value
   meaning), so `case x when Regexp` is a type test that narrows.

`Regexp.try_convert` is NOT this rung: `Array.try_convert`/`Hash.try_convert`/
`String.try_convert`/`Integer.try_convert`/`IO.try_convert` are emitted
literally and Crystal has no such class methods (`undefined method
'try_convert' for Array(T).class`), so that program needs a whole helper
family and stays REFUSED.
