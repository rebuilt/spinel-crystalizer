# 2026-11-10 — `Encoding::UTF_8`/`US_ASCII` constants and a nested namesake

Item: M3, iteration 861. Frontier: `test_builtin_const_path_beside_nested_namesake`
(an `undefined constant Encoding::US_ASCII` singleton of the survey).

## Measured shape

```ruby
module AS
  module JSON
    module Encoding; U2028 = "u2028"; end
    LINE_SEP = Encoding::U2028          # the program's own nested module
  end
end
class Foo
  class Encoding; BINARY = 7; end
  def self.binary = Encoding::BINARY    # the program's own constant (7)
end
module Mime; class UriEncoder
  US_ASCII = Encoding::US_ASCII         # Ruby's BUILTIN encoding
end; end
p Encoding::BINARY.to_s                 # Ruby: "ASCII-8BIT"
```

Crystal has no `Encoding` type, so the builtin reads were `undefined constant`.
Two facts had to be separated: a read lexically inside a body that nests its own
`Encoding` names THAT type (Crystal resolves it lexically), while any other read
names the builtin. The nested declarations register under FLATTENED names
(`Foo__Encoding`), so a leaf comparison is what identifies the namesake.

## Change

- `cr_emit_const_path`: `Encoding::<NAME>` for the exact Ruby encoding members
  (`UTF_8`, `US_ASCII`, `ASCII_8BIT`/`BINARY`, `UTF_16*`, `UTF_32`, `ISO_8859_1`,
  `EUC_JP`, `Windows_31J`) emits the `SpEncoding` value the Regexp#encoding shim
  already answers (same name rendering), gated on NO lexical namesake.
- `cr_lexical_type_decl` walks the AST parent chain: a `ClassNode`/`ModuleNode`
  ancestor (or the program body) whose immediate body declares a type whose
  LEAF is `Encoding` suppresses the remap.

## Result

`test_builtin_const_path_beside_nested_namesake` BUILDFAIL→**PASS**
(`US-ASCII`, `UTF-8`, `US-ASCII`, `ASCII-8BIT`, `u2028`, `u2028`, `7`).
Manifest delta is exactly 2 programs: the target and `test_poly_int_chr_encoding`,
which moved to its next seam (`Integer#chr(Encoding::UTF_8)` — Crystal's `Int#chr`
takes no argument) and held its BUILDFAIL. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,779**, DIFF 32, EXITDIFF 2, BUILDFAIL **190**, REFUSED
**7,156** (9,159 programs).
