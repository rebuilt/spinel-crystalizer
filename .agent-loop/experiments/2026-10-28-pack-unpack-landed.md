# 2026-10-28 — `Array#pack` / `String#unpack1` landed (+6 PASS)

Item: the pack chain, completed. Iteration 162 built and verified the port but
reverted it because five programs moved one seam forward into DIFF/BUILDFAIL.
Since then the NUL-aware `strip` (163) and the nil-answering `s[i..]` (165)
landed, and this iteration closed the rest.

## Final shape

- `cr_pack_fmt_ok(fmt, unpack)` — only a LITERAL format whose every directive is
  covered is translated: pack `C` `n` `U` `m0`, unpack `C`; counts and `*`
  accepted. **Narrowed from the iteration-162 set**: `E`+`Q<` and `B` are gone
  because the two programs that use them need a Bignum (`Q<` high bit) and a
  boxed-string slice, so they stay REFUSED instead of becoming DIFF.
- An uncovered format is now refused **by name**. That also closes a hole: a
  `pack` on a poly-array receiver slipped past the concrete-receiver gate and
  emitted Crystal's non-existent `.pack` (a bare BUILDFAIL); it is a named
  refusal now.
- Conditionally emitted `sp_pack` (boxes the receiver's elements, hand-written
  strict base64 so no `require`) and `sp_unpack1` (with an `SpStr` overload).
- `sp_ruby_class_name` maps Crystal's file/IO exception classes to Ruby's names
  (`File::NotFoundError` → `Errno::ENOENT`, `AlreadyExists`/`AccessDenied`,
  `File::Error`/`IO::Error` → `IOError`). That helper is emitted into every
  program, so the manifest moves wholesale **by construction** (the iteration-136
  precedent); the semantic surface is only the rendered name of those five
  classes, and every baselined-PASS program that mentions `File`/`Dir`/`IO`/
  `Errno`/`FileTest` (30 of them) was re-run.

## Measurement

Nine-program pack subset (all REFUSED at baseline):

```
6 PASS  2 REFUSED  1 BUILDFAIL
PASS      array_pack_returns_string, binary_string_length_bytes, pack_utf8,
          string_search_binary, strip_nul, file_size
REFUSED   float_no_fma_contraction (E + Q<: Bignum), str_endless_range_from_zero (B*)
BUILDFAIL bundle_file_a (e.message is String?)
```

39-program IO/File + pack subset: 36 PASS, 2 REFUSED, 1 BUILDFAIL — every
baselined PASS preserved.

## Follow-up

`bundle_file_a` is REFUSED→BUILDFAIL: it calls `e.message.includes?(...)` and
Crystal's `Exception#message` is `String?`. An assert would build it, but
iteration 119 measured that the assert makes three BUILDFAILs build and each
then DIFFs (one genuinely diverging), so it stays parked.

## Conclusion

Landed: +6 PASS, 1 REFUSED→BUILDFAIL (recorded). Expected adopted-relative
counts: PASS 994, DIFF 71, BUILDFAIL 305, REFUSED 6,563 (7 refused programs
move: 6 to PASS, 1 to BUILDFAIL).
