# `s << int` appends the codepoint, not its digits

Date: 2026-11-01 (iteration 445).

## Question

`test/string_lshift_int_codepoint.rb` (baselined DIFF, fixable, family
`string-faces`, issue #882):

```ruby
s = String.new("hello")
s << 33
puts s.inspect        # "hello!"
s2 = String.new("ab")
s2 << 12354
puts s2.inspect       # "abあ"
```

CRuby's `String#<<` with an Integer appends the UTF-8 character for that
codepoint. Crystal's `String#<<` has no Integer overload, and the emitter
routes a mutable String through the runtime helper `sp_mut_shovel`, whose
`SpStr#<<` does `@io << other.to_s` -- i.e. the DECIMAL DIGITS.

## Measurement 1: what was emitted and printed

```
sp_mut_shovel(s, 33_i64)        -> "hello33"
sp_mut_shovel(s2, 12354_i64)    -> "ab12354"
```

## Measurement 2: the error path

```sh
ruby -e 'begin; "a" << 0x110000; rescue => e; p e.class, e.message; end'
# RangeError / "1114112 out of char range"
```

Crystal's `Int#chr` raises `ArgumentError` with `"0x110000 out of char range"`,
so a bare `.chr` would answer the right character but the wrong class and text
for an out-of-range value.

## Implementation

- `cr_emit_str_append_arg` (used by the `sp_str_shovel`, `sp_mut_shovel` and
  `sp_mut_concat` arms): an Integer argument is wrapped in
  `sp_str_chr_of(...)`; every other argument keeps its old emission.
- A gated runtime helper:

  ```crystal
  def sp_str_chr_of(n : Int) : Char
    raise RangeError.new("#{n} out of char range") if n < 0 || n > 0x10FFFF
    n.chr
  end
  ```

  `RangeError` is declared by the existing conversion block, so that block is
  also tagged on `uses_str_chr_of`.
- Ruby's `String#concat(Integer)` has the same rule (measured `"a".concat(33)`
  is `"a!"`), so the `concat` arm takes the same argument spelling.

The `SpStr#<<` runtime body is untouched: a `Char` argument already reaches
`@io << other.to_s` as the character, so the change costs no emission for
programs that never append an Integer to a mutable String.

## Result

Manifest delta is 3 programs. A targeted run of all three:

```
test_string_lshift_int_codepoint    DIFF      -> PASS   (the target)
test_poly_string_append_integer     DIFF      -> PASS   (same rule: `a << -1` now
                                                         raises Ruby's RangeError,
                                                         `c << 0x3042` appends あ)
test_string_append_boxed_integer    BUILDFAIL  -> BUILDFAIL  (next seam unchanged:
                                                         `bytesize` on the same
                                                         `String | Int64` parameter)
```

No PASS regression, no new DIFF. Gate green (inventory unchanged -- rows stay
until the next full run adopts the transitions -- ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,390**, DIFF **100** (10 fixable), BUILDFAIL 320,
REFUSED 7,347. Next item: the other fixable DIFF rows and the remaining concat
element-type programs.
