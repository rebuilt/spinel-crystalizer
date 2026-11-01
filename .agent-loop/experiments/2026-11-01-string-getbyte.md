# 2026-11-01 — String#getbyte translates through a runtime dispatch (2 PASS)

## Item

`undefined method 'getbyte' for String` in two programs. Ruby's
`String#getbyte(i)` answers the byte at `i` as an Integer (negative counts from
the end) and nil out of range; Crystal has no `getbyte` on String. In
`test_poly_dispatch_arity_mismatch_collision` the call also has to beat the
builtin stand-down for a name a user class owns (`Shadow#getbyte(a, b)`), and
the receiver is a poly value (`pick("abc")`) whose Crystal instantiation is a
String.

## Change

- A `getbyte` arm for a String/SpStr/poly/unknown receiver with one Int
  argument emits `sp_getbyte(recv, i)`, asserting `.not_nil!` in a
  nil-intolerant position (Ruby raises NoMethodError at a nil use) and keeping
  the nilable answer otherwise.
- Gated helpers: `sp_str_getbyte(s : String, i)` applies Ruby's negative index
  and nil-out-of-range rule (`s.to_slice[i]` is the byte), and
  `sp_getbyte(v, i)` dispatches String/SpStr and raises NoMethodError for any
  other class, so a poly parameter whose call sites are strings compiles while
  an integer receiver still fails at run time as in Ruby.

## Result

Manifest delta is 4 programs:

- `test_poly_dispatch_arity_mismatch_collision` BUILDFAIL→**PASS**;
- `test_source_encoding_latin1_literal` REFUSED→**PASS** (it uses getbyte on a
  Latin-1 literal);
- `test_string_append_boxed_integer` keeps BUILDFAIL, its first error now the
  `bytesize` on the same `String | Int64` parameter (the next seam);
- `test_ivar_recv_before_call_arg` REFUSED→BUILDFAIL exposure.

No baselined PASS changed status; no new DIFF. Agent gate green; ledger
agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,353**, BUILDFAIL 341, REFUSED 7,358.
