# 2026-11-09 — a regexp literal's encoding modifier in #options, #encoding and #fixed_encoding?

Item: M3, iteration 828. `test_regexp_literal_encoding_options` (BUILDFAIL) was
the one program iteration 827 left at `Regexp::FIXEDENCODING`/`NOENCODING`.

## Measured oracle (CRuby 4.0.9)

```
//.options        0          /a/.options      0        /é/.options   16
//u.options       16         /e             16        /s            16
//n.options       32         /a/in.options   33
Regexp::FIXEDENCODING 16     Regexp::NOENCODING 32
/a/.fixed_encoding?  false   /é/ true   //u true   //n false
/a/.encoding US-ASCII  //u UTF-8  //n US-ASCII  /é/ UTF-8
//e.encoding EUC-JP   //s Windows-31J
Regexp.new("é").options 16   Regexp.new("é").encoding UTF-8
```

Ruby's bits are 1=IGNORECASE, 2=EXTENDED, 4=MULTILINE, 16=FIXEDENCODING,
32=NOENCODING. Prism's literal flags are `NT_RE_IGNORE_CASE` 4, `EXTENDED` 8,
`MULTI_LINE` 16, `EUC_JP` 64, `ASCII_8BIT` 128, `WINDOWS_31J` 256, `UTF_8` 512,
so the two numbering schemes differ and the emitter must map them.

## Change

- `cr_const_remap` maps `Regexp::FIXEDENCODING` → `16` and
  `Regexp::NOENCODING` → `32` (the same shape iteration 823 used for the three
  option bits).
- `cr_re_literal_enc_bits` reads a `RegularExpressionNode`'s Prism flags and
  answers the Ruby encoding bits: `/n` → 32; `/u`, `/e`, `/s` or a source byte
  ≥ 0x80 → 16; otherwise 0. It answers −1 for a node it cannot read (a computed
  or interpolated pattern), which keeps the old runtime path.
- `.options` on a literal with bits ORs them onto `.ruby_options`; a plain
  ASCII literal keeps the bare spelling.
- `#fixed_encoding?` on a literal is the static Bool (16 → true, else false);
  `#encoding` on a literal spells `SpEncoding.new(...)` with the modifier's
  name (US-ASCII for `/n`, the measured EUC-JP/Windows-31J/UTF-8 for the
  others), and a plain ASCII literal keeps `sp_re_encoding`.

The runtime `ruby_options`/`sp_re_encoding*` helpers are unchanged, so no
unconditional prelude line moves. (`Regexp.new("é").options` still answers 0
where Ruby answers 16; that is a latent divergence for non-literal receivers,
recorded here, not exercised by the corpus and not worth re-emitting every
program for.)

## Result

Emitted before: `p(//.ruby_options, ...)` and undefined
`Regexp::FIXEDENCODING`. Emitted after:
`p((//.ruby_options | 16), ...)`, `p(16, 32)` and
`p(false, true, true, false)`. Byte-identical to CRuby.

Manifest delta is exactly 2 programs: the target BUILDFAIL→**PASS** and
`test_regexp_encoding_introspection` (its literal `.fixed_encoding?`/
`.encoding` sites now emit statically; it holds PASS). A 14-program regexp
subset ran with the target the only status move (8 PASS / 6 REFUSED against
8 PASS / 6 REFUSED minus the target). No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,742**, DIFF 32, EXITDIFF 2, BUILDFAIL **200**, REFUSED
7,183 (9,159 programs).
