# 2026-11-24 — `casecmp?` with Ruby's full Unicode case fold (phase n69)

Item: `## NEXT` named the `casecmp?` family. `SPINEL_CRYSTAL_WHYS=1` over
`test/*casecmp*.rb` showed all four refused programs name
`method 'strcasecmp?'` as their first (and only) obstacle:

    test/casecmp_p_fold.rb            unsupported=3
    test/boxed_symbol_casecmp.rb      unsupported=2
    test/casecmp_boxed_recv_block.rb  unsupported=1
    test/string_casecmp.rb            unsupported=2
    test/symbol_casecmp.rb            unsupported=1
    test/string_slice_casecmp_succ.rb unsupported=2   (also 'succ')

`String#casecmp?` is an internal method: the analyzer keeps the name Ruby's
`strcasecmp?`, so that is the name the emitter claims.

## What Ruby actually answers (ruby 4.0.9)

    "É".casecmp("é")        => -1        "É".casecmp?("é")        => true
    "ß".casecmp("ss")       => -1        "ß".casecmp?("ss")       => true
    "İ".casecmp?("i̇")       => true      "ß".casecmp?("ẛ")        => true
    :a.casecmp(:a)          => 0         :a.casecmp?(:a)          => true
    :sym.casecmp("sym")     => nil       "a".casecmp(:a)          => nil
    1.casecmp?("a")         => nil       1.casecmp("a")           => nil
    nil.casecmp?("a")       => NoMethodError (undefined method 'casecmp?' for nil)

So `casecmp` is an ASCII byte compare (phase 93's `sp_casecmp_fold` — kept
untouched), while `strcasecmp?` is a CASE FOLD test: the operands need not be
comparable at all, and only two operands of the same kind (String/String,
Symbol/Symbol) can answer true.

## Hypothesis 1: fold equality is `downcase(:fold)` equality — PROVEN

`ruby -e` over 400,000 random pairs drawn from a pool that mixes ASCII case,
`ß`, `ẛ`, `İ`, `ı`, Turkish `i`/`İ`, Greek `Σ`/`σ`/`ς`, Cherokee and Georgian
letters, empty strings and embedded punctuation:

    a.casecmp?(b) == (a.downcase(:fold) == b.downcase(:fold))   # 0 mismatches

Ruby's `casecmp` C helper (rb_str_comparable + case-folded eachchar_equal) is
therefore reproducible as one fold then `==`. Encoding compatibility is the only
extra rule (`String#casecmp` returns nil for two incompatible encodings; both
targets here are UTF-8, and a non-UTF-8 operand is handled byte-wise, below).

## Hypothesis 2: which fold table — EXCEPTIONS ONLY IS ENOUGH

Two tables were generated (tools/gen_unicode_case_fold.rb, from CRuby 4.0.9's
own `downcase(:fold)` over every code point, folded through Crystal 1.19.1's
`Char#downcase`):

    full          1559 rows (38,786 chars)  -> 42,405 emitted bytes, build 1.42 s
    exceptions     298 rows ( 6,942 chars)  ->  8,767 emitted bytes, build 1.43 s

297 of the 1,559 folded characters are just `Char#downcase`; the exceptions are
the multi-char expansions and the 86 characters whose fold is themselves (`ß`,
`ẛ`, `İ`, `ı`, Cherokee, Georgian …). The remaining 1,262 rows add 34 KB of
emitted source for no measured gain, and the same trade is already the house
rule in `sp_str_swapcase`, which leans on Crystal's `Char` mapping and records
its `Lt` title-case residual. **Chosen: the 298-row exception table, per char
`EX[ch.ord]? // ch.downcase`**, plus a byte-wise ASCII fold when
`!s.valid_encoding?` — that is what makes `"\xC3".b.casecmp?("Ã")` false and
`"É".b.casecmp?("é".b)` true, exactly as the BINARY test asks.

Build time was measured with `time crystal build --release` on the real emitted
file, and is unchanged (Crystal's own `Char#downcase` is a big table too).

## Bugs the probes caught

* `Char#value` does not exist in Crystal 1.19.1 — `ordinal`/`ord` does; the
  generated lookup key is `ch.ord`.
* `String#char_at(i)` indexes **characters** while `i += ch.bytesize` counts
  **bytes**: the first multibyte character worked and the second raised
  `IndexError` (`char_at': Index out of bounds`). The fold now walks
  `s.each_char` (the byte-wise branch keeps `byte_at`).

## Landed shape

`src/unicode_case_fold.inc` (generated, `#include`d) +
`tools/gen_unicode_case_fold.rb` (the generator), gated on `uses_casecmp_p`:

    module SpFold
      EX = ...                    # 298 exception rows
    def self.fold(s : String)     # exception table else Char#downcase
    def self.fold_bytes(s)        # ASCII fold over bytes, non-UTF-8 subject
    sp_casecmp_p_fold(s)          # nil for an invalid UTF-8 subject
    sp_casecmp_p(recv : String | Symbol | Char, other)        -> Bool
    sp_casecmp_p(recv : SpStr, other : String | Symbol | Char)-> Bool
    sp_casecmp_p(x, y)                                        -> Bool?   # kinds differ => nil
    sp_casecmp_p_str_of(x)                                    -> String? # non-text => nil
    sp_casecmp_p_any(x, y)                                    -> Bool?   # poly receiver

The emitter arm: a definite string-ish receiver takes the typed
`sp_casecmp_p(recv.to_s, arg.to_s)`; a POLY/UNKNOWN receiver takes
`sp_casecmp_p_any(recv, arg)` (the argument is NOT `.to_s`'d, so a user object
answers Ruby's nil instead of its inspect). A Symbol-vs-String mix, a non-text
argument and a non-text receiver stay **named refusals** — the two Symbol/String
programs in the family keep their refusals honestly rather than emitting a
comparison that would answer true where Ruby answers nil.

## Result

    bin/spinel ... | crystal build --release   # all three byte-identical
    test/casecmp_p_fold.rb    REFUSED -> PASS
    test/string_casecmp.rb    REFUSED -> PASS
    test/symbol_casecmp.rb    REFUSED -> PASS

    bash scripts/crystal_corpus.sh <the 4 remaining casecmp programs>  -> 3 PASS, 1 REFUSED
    emission manifest delta: exactly those 3 programs (9159 programs, 2335 emitted, 6824 refused)

`test/casecmp_p_binary_bytes.rb` stays REFUSED on its own first obstacle
(`test/casecmp_p_binary_bytes.rb:4: method 'b' is not in the Crystal subset`),
`test/boxed_symbol_casecmp.rb`, `test/casecmp_boxed_recv_block.rb` and
`test/string_slice_casecmp_succ.rb` on theirs (`succ`, and the boxed Symbol
receiver). No baselined PASS moved.

## Residual (measured, not attempted)

* The fold ignores the Turkic (`:turkic`) and Lisp symbol (`:ascii`) fold
  modes; no corpus program asks for them (they are `downcase(:turkic)` calls).
* `Symbol#cmp` is not reachable: the fold is done through `to_s`, and a Symbol
  receiver answers through the same helper, so `:a.casecmp?(:a)` is true while
  `:a.casecmp?("a")` refuses rather than answering nil at run time.
* Title-case (`Lt`) mapping, already recorded for `swapcase`, is inherited here
  too: the fold is `Char#downcase` outside the exception set.
