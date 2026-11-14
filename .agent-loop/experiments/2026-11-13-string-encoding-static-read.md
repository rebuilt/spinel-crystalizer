# Encoding facts on a String: which read can be proven statically? (iter 7)

Item (driver HANDOFF): `String#encoding` (8 programs whose ENTIRE why set is
`method 'encoding' is not in the Crystal subset`) with `String#b` (5) as its
sibling. These programs PRINT the value, so a wrong encoding is a DIFF, which is
worse than the refusal the programs already carry.

## Measured (CRuby 4.0.9, the oracle)

| expression | CRuby |
|---|---|
| `"abc".encoding` | UTF-8 (the SOURCE encoding, not derived from the bytes) |
| `"a\x80b".encoding` | UTF-8 (invalid UTF-8 bytes do not change it) |
| `"\xff".encoding` | UTF-8 |
| `:a.encoding` | US-ASCII (a Symbol DOES derive from ASCII-ness) |
| `"x".b.encoding`, `[65].pack("C").encoding`, `String.new.encoding` | ASCII-8BIT |
| `Encoding::BINARY.name` / `.inspect` | `"ASCII-8BIT"` / `#<Encoding:BINARY (ASCII-8BIT)>` |
| `Encoding::UTF_8 == Encoding::UTF_8` | true |
| `Encoding::UTF_8.class` | Encoding |
| `enc.ascii_compatible?` / `enc.dummy?` | true / false for UTF-8, US-ASCII, ASCII-8BIT |
| `("abc".b + "\303\251").encoding` | UTF-8 (an ASCII-only operand gives way) |
| `("\377".b + "abc").encoding` | BINARY (ASCII-8BIT) |

So the handoff's premise "Ruby derives a String's encoding from its bytes" is
WRONG for a String (that is Regexp/Symbol). Spinel's model is already exactly
right: its Strings are UTF-8 (`spinel_parse.c:221` documents that even a
`# encoding: binary` source gives literals UTF-8). The only other name a String
can carry is the ASCII-8BIT tag that `b`/`pack`/`String.new`/IO reads set.

## Discriminating probe (A) — what HEAD already answers

`probe2.rb` (Encoding constants only, no String#encoding): emits, builds, runs:

    #<Encoding:UTF-8>   (correct)
    false               (Encoding::UTF_8 == Encoding::UTF_8 — Ruby: TRUE)
    false               (correct)
    "ASCII-8BIT"        (correct)
    SpEncoding          (.class — Ruby: Encoding)

So the existing `SpEncoding` value has two latent divergences (no corpus program
reaches them: the programs that compare encodings are all refused today), and
`String#encoding` is refused on every definite receiver.

## Conclusion

The read is a STATIC fact whenever the value's construction is visible: a plain
String literal is UTF-8, `X.b`/`a.pack(...)`/`String.new`/`String.allocate` are
ASCII-8BIT, and a copy/dup/`+`/`tap`/single-write-local preserves or recomputes
it. Anything else (`force_encoding`, a method's return, an IO read, a mutation
history) is NOT provable and keeps its named refusal — `nil_ok`/`class_render`
are call-site flags, so a refused `encoding` site poisons its whole print
argument list, which is why a partial rung must still REFUSE rather than answer
nil there.

`b` itself is NOT landed: `test_binary_string_index_byte_offsets` proves a plain
`b` -> `dup` translation diverges (Ruby counts BYTES in an ASCII-8BIT index and
CHARACTERS in a UTF-8 one; Crystal always counts bytes), so `b` waits on the
binary-string representation, not on this read.

## Landed (this iteration): the static read, and the probes that bounded it

`cr_str_enc_name` (src/codegen_crystal.c, above `cr_emit_call_special`) answers
the name; the `encoding` arm in `cr_emit_call_special` emits
`SpEncoding.new("<name>")` for it and claims nothing else, and the print-context
`.class` fold names `Encoding` for such a value (`cr_expr_is_encoding_value`).
Discriminating probes, CRuby 4.0.9 against the emitted binary:

| program | CRuby | emitter before | emitter now |
| --- | --- | --- | --- |
| `p "abc".encoding` | UTF-8 | refused | UTF-8 |
| `p :a.encoding` / a non-ASCII symbol | US-ASCII / UTF-8 | refused | US-ASCII / UTF-8 |
| `p "x".b.encoding` | ASCII-8BIT | refused | ASCII-8BIT |
| `p "x".encode.encoding` | UTF-8 | refused | UTF-8 (`encode` KEEPS: no default_internal) |
| `p [65].pack("C").encoding` | ASCII-8BIT | refused | ASCII-8BIT |
| `p [65].pack("U").encoding` | **UTF-8** | refused | refused (`U`/`u` excluded) |
| `s = String.new; p s.encoding` | ASCII-8BIT | refused | ASCII-8BIT |
| `s = String.new; s << 255; p s.encoding` | depends on bytes | refused | refused (mutator guard) |
| `t = String.new; t += "e"; p t.encoding` | **UTF-8** | refused | refused (`foo=` rebind guard) |
| `p String.new(encoding: Encoding::UTF_8).encoding` | UTF-8 | refused | refused (argc != 0) |
| `def f(v); v.encoding; end` | — | refused | refused (no static value) |

The `+=` row is the one that would have shipped a wrong answer: Prism spells an
operator-assignment on a local as a call node whose RECEIVER is the local read,
so `cr_local_single_write_value` still saw "one write" and the walk answered the
first value's ASCII-8BIT where Ruby's `+` picks the operand that is not
ASCII-only. Any `foo=`-shaped message on the name is now taken as a rebind
(`==`, `!=`, `<=>`, `<=`, `>=` excepted — those never rebind).

The answer REPLACES the whole call, so anything under it is not emitted and its
side effects are dropped. That is sound only because every rule follows a pure
shape: a literal, a Symbol, a local read, `b`/`dup`/`clone`/`freeze`/`encode` on
a value that is itself one of those, `String.new`/`allocate` when the program
declares no `String` class, and a `pack` whose receiver is an array literal of
literal elements. `pack` needed that last guard explicitly — `[compute].pack("C")`
would otherwise lose `compute`'s effect.

Measurement: `crystal_emission_manifest.sh generate` names a delta of exactly
SEVEN programs — the four REFUSED→emitted targets (`test_encoding_class_queries`,
`test_encoding_constant_compare`, `test_float_hex_encoding_isa_bool_wave10`,
`test_string_encoding`) plus three whose hash moved because the prelude's
`class SpEncoding` gained `==`/`eql?`/`hash(hasher)`/`ascii_compatible?`/`dummy?`
and ASCII-8BIT's `inspect` (`test_builtin_const_path_beside_nested_namesake`,
`test_regexp_encoding_introspection`, `test_regexp_literal_encoding_options`).
All seven were run through the corpus harness: **7 PASS**, so the three
baselined PASSes hold and the four move REFUSED→PASS. Gate green (2,110 emitted,
inventory clean at 33 rows, ledger agree=115 refuse=17 diverge=2 — the two
`now AGREES` NOTEs are the pre-existing `p25_diverge_hash_pair_is_array` and
`p25_diverge_bool_class_identity`, whose emission the manifest shows unchanged).

Not landed, with the reason: `b` (the binary-index representation, see above),
the `+` compatibility rule (every `+` target in the corpus also needs `b`), and
the receiver positions the walk cannot see — a method PARAMETER
(`test_encoding_ascii_compatible`'s `def escape_html(string)`,
`test_poly_string_encoding`'s `def enc_of(v)`) and a method's returned value.
Those three programs are the remaining four of the eight sole-`encoding` ones
and they need the parked per-call-site parameter model, not a name table.
