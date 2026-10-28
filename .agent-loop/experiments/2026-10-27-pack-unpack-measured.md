# 2026-10-27 — `Array#pack` / `String#unpack1`: measured, one seam short

Item: the `pack`/`unpack` family (12 sole-obstacle programs, the largest
remaining *self-contained* rung after the conversion methods).

## Hypothesis

Crystal has no `Array#pack` or `String#unpack` at all, so a directive-level port
(like the sprintf one) could close 8–12 REFUSED programs. To stay honest the
emitter would translate only a LITERAL format whose every directive the runtime
covers; anything else keeps its named refusal.

## Implementation measured

- `cr_pack_fmt_ok(fmt, unpack)`: a validator over the covered set —
  pack `C` `n` `U` `m0` `E`, unpack `C` `Q<` `B` `H` (with `N`-style counts and
  `*`; `m` only as `m0`; `Q` only little-endian, because the big-endian form can
  produce a Bignum). A validator-order bug (`count`/`*` parsed BEFORE the
  directive) was found by the first emit probe and fixed.
- A conditionally emitted runtime block: `sp_pack(a, fmt)` (boxing the receiver's
  elements, so any array element type works) and `sp_unpack1(s, fmt)` (with an
  `SpStr` overload), including hand-written strict base64 (no `require`).
- Call-site arms before the builtin allowlist gate: `pack` on an array receiver
  and `unpack1` on a String, both with a literal format, no keywords.

Verified against CRuby on the exact program expressions: `pack("C*")`,
`pack("nn")`, `pack("m0")` (padding for 1/2/3-byte remainders), `pack("U*")`
(UTF-8 codepoints), `pack("E")` + `unpack1("Q<")` (`1.5` → `3ff8000000000000`),
`unpack1("B*")`, `unpack1("C")` on short input (`nil`).

## Measurement (9-program manifest diff, all REFUSED at baseline)

```
4 PASS   4 DIFF   1 BUILDFAIL
PASS        array_pack_returns_string, binary_string_length_bytes,
            pack_utf8, string_search_binary
DIFF        strip_nul                    (String#split on embedded NUL)
            str_endless_range_from_zero  (`bits[0..]`, an endless-range String index)
            float_no_fma_contraction     (dies after the first line: `to_s(16)`)
            file_size                    (File error class: expected Errno::ENOENT)
BUILDFAIL   bundle_file_a               (`e.message` is String?)
```

The translation itself is correct in every case — each failure is the program's
NEXT seam, which the pack refusal had masked. A REFUSED→DIFF cannot be
inventoried until a full corpus run makes the program DIFF in the adopted
baseline (the iteration-128 precedent), so the rung is **not landed**: the tree
is reverted and the gate is green with no source change.

## Conclusion

`pack`/`unpack1` is worth ~4 PASS the moment three latent seams are closed
(embedded-NUL `split`, endless-range String index, `to_s(16)` on a boxed
integer) plus the `Errno`/`e.message` classes. Recorded in BLOCKERS.md. Next
rung should be one of those latent seams, measured against these five programs
directly.
