# String#each_line argument forms (iteration 60, phase n244)

## Hypothesis

`test/each_line_separator_with_chomp` and
`test/each_line_nil_separator_and_paragraph_chomp` are each one obstacle away:
the String `each_line` arm accepts `chomp:` only as a literal `true`/`false`,
and it refuses a separator whose analyzer kind is not provably String/nil.

## Measurements

At HEAD (`b479b867f`):

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/each_line_separator_with_chomp.rb -S
# a String#each_line with a separator argument (Crystal's each_line has no separator form)
# line 3: s.each_line(sep, chomp: ch)   -- chomp value is a parameter (Bool|Nil)
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/each_line_nil_separator_and_paragraph_chomp.rb -S
# same reason, line 19: s.each_line(boxed(nil))  -- separator is poly
```

`--emit-types` on a reduced probe:

- `maybe(false)` (a `String | Nil` return) is typed `string`, so the existing
  separator gate already accepts it and the emitted `String?` fits
  `sp_rb_lines(..., sep : String?)`.
- `boxed(nil)` (`def boxed(x) = [1, x][1]`) is typed `poly`; the emitted
  Crystal value is `String?` (`def boxed(x : String?)`), but the analyzer kind
  is POLY so the gate refused.
- `[true, nil][0]` is emitted with `.as(Bool)` (the index emitter casts to the
  selected element), and the `ch` parameter is `Bool | Nil`, so
  `sp_truthy` (Bool/Nil overloads) is exact.

Hand-patching line 19 to a literal `nil` made the program emit but not build:
`boxed(s).each_line(nil)` is a poly receiver (analyzer POLY, emitted
`String?`) and Crystal's `String#each_line` rejects a nil positional argument
(`expected argument #1 to 'String#each_line' to be Bool, not Nil`), so the
poly receiver was the second seam.

Ruby probes (4.0.9):

```
s.each_line(2)     # TypeError: no implicit conversion of Integer into String
s.each_line(2.7)   # TypeError: no implicit conversion of Float into String
s.each_line(:x)    # TypeError: no implicit conversion of Symbol into String
s.each_line(W.new) # W#to_str coerces: ["a,", "b,", "c"]
s.each_line(nil, chomp: true).to_a == ["a,b\n\nc\n"]   # nil separator ignores chomp
s.each_line(",", chomp: 0) / chomp: "" chomp          # chomp is TRUTHINESS
```

So String#each_line has no limit form, a non-String/nil separator (without
`to_str`) is Ruby's TypeError, and `chomp:` is truthiness.

## Conclusion / change

- Carry the `chomp:` VALUE node and emit it through `cr_emit_chomp_bool`
  (literal booleans unchanged, anything else `sp_truthy`).
- A separator whose kind is not provable goes through the gated `sp_rb_sep`
  runtime dispatch (String / SpStr / nil answer Ruby's value, anything else
  raises Ruby's TypeError), gated off a program-defined `to_str`.
- A poly/unknown/emitted-union receiver of an argument form goes through the
  gated `sp_rb_each_line_str` normalizer (String / SpStr, else Ruby's
  NoMethodError naming each_line), gated off a program-defined `each_line`.

Result: both programs print CRuby's `.expected` byte-identically and exit 0
(REFUSED→PASS each). Manifest delta is exactly those two programs. A
126-program `.each_line`/`readlines`/`.lines(` subset reports 34 PASS with the
two targets the only status moves; the three n243 canaries hold PASS.

Residual: `test/boxed_each_line_args` still refuses on its keyword-hash
positionals and its `NoMethodError` rescue; `test/io_lines_chomp_paragraph`
still refuses on the POLY separator of `f.gets(opts[:sep])` (an IO#gets
argument dispatch where Int/Float is a limit).
