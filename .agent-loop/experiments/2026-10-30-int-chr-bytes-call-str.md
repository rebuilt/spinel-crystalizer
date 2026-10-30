# Integer#chr bytes + definite-String call receivers (iteration 275)

## Hypothesis

`sp_int_chr` was `n.chr.to_s`: Crystal's `Int#chr` UTF-8-encodes the codepoint,
so `200.chr` is two bytes where CRuby answers the single binary byte `\xC8`.
And `cr_recv_definite_str` rejected every CallNode, so `0.chr.ord`,
`b[0].ord` and `s.lines.first.chomp` were named refusals even when the call's
analyzer type is a definite String.

## Probes

Crystal keeps an invalid UTF-8 byte string and its byte API stays exact:

```crystal
s = String.new(Bytes[0_u8, 0xC8_u8])
s.bytesize           # 2
s.size               # 2
s.byte_at(1)         # 200
s[1, 1]?             # "\xC8"
```

so `String.new(Bytes[n.to_u8])` is Ruby's one-byte answer for 0..255.

## Experiments

### 1. Helper spelling

The corrected helper must raise `RangeError` outside 0..255. The per-program
`class RangeError` is emitted in the POST-body prelude; the first cut put
`sp_int_chr_b` beside the pre-body `sp_int_chr`, so `g.uses_int_chr` was still
0 when it was emitted: every chr program lost the helper and four baselined
PASSes turned BUILDFAIL. Moving the conditional block next to the `RangeError`
emission fixed it.

The old `sp_int_chr` text is left byte-identical (it is in the pre-body prelude
of every program), so a program that does not use chr keeps its manifest hash.

### 2. Definite-String calls

Broad `cr_recv_definite_str` relaxation to any call typed String, over the 101
programs that mention `.ord`/`.chomp`/`.chop`/`.chr`:

```
REFUSED -> PASS       string_with_embedded_nul
REFUSED -> DIFF       bare_gets_reads_argf
REFUSED -> DIFF       exception_backtrace_as_condition
REFUSED -> BUILDFAIL  io_nul_bytes
REFUSED -> BUILDFAIL  poly_string_char_index
```

The two DIFFs are the note's known hidden gaps (ARGF and the line-enumerator
backtrace). Narrowed: `gets`/`lines`/`first`/`last` calls stay refused, and an
index read is allowed only when its receiver is itself a String (so
`s.lines.first`'s desugared `s.lines()[0]` stays refused, while `b[0]` and
`data[5]` are allowed). Final measurement over the same 101 programs:

```
REFUSED -> PASS       string_with_embedded_nul
REFUSED -> BUILDFAIL  io_nul_bytes        (data.size on a nilable read)
REFUSED -> BUILDFAIL  poly_string_char_index (top-level ivar)
```

No new DIFF or EXITDIFF, no PASS regression. Manifest delta is exactly nine
programs, every one a chr emitter.

## Conclusion

Landed. Expected at HEAD: **PASS 1,148**, DIFF 57, BUILDFAIL 318, REFUSED 6,414.
The probe also confirms the `String#bytes` (Array(UInt8) vs Array(Integer)) item
is separate and was not needed here.
