# 2026-10-27 — Ruby's NUL-aware `String#strip`, step 1 of the pack chain

Item: the first latent seam behind the iteration-162 `pack` measurement —
`test_strip_nul` answered `[0, 104, 105, 0]` where CRuby answers `[104, 105]`.

## Hypothesis

Ruby's `String#strip`/`#lstrip`/`#rstrip` remove the set `"\0\t\n\v\f\r "`;
Crystal's `strip` only removes whitespace, so the NUL byte Ruby strips survives.
The emitter passed the call straight through, so every program that trims binary
data (a `pack("C*")` string, a socket read) disagrees silently.

## Change

A conditionally emitted runtime trim (`uses_str_strip`) over the byte set
`0 9 10 11 12 13 32`, cutting with `byte_slice` at ASCII boundaries, with `SpStr`
overloads (`s.to_s` first). The call-site arm covers `strip`/`lstrip`/`rstrip`
with no arguments on a `TY_STRING`/`TY_STRBUF` receiver, before the generic
builtin path. `strip!`/`lstrip!`/`rstrip!` are untouched (the mutable-buffer
rung owns them).

Verified on a probe against CRuby: `"\0hi\0"` (tones), `"\0\0h\0i\0"` (interior
NUL survives), `"  hi  "`, `"\tx\n"`, `"ab  "`, `"  ab"`, and `+"  x  "` (an
SpStr) — byte-identical.

## Measurement

Manifest diff: exactly **3 programs** (all baselined PASS) — every other `strip`
call in the corpus sits on a receiver type the arm does not claim:

```
3/3 PASS preserved   0 regressions   0 gains (nothing to gain yet)
```

`test_strip_nul` itself still REFUSED (it needs `pack("C*")`, reverted at
iteration 162). This is a correctness step that removes a silent divergence; it
carries no PASS gain on its own.

## Chain status (from the iteration-162 measurement)

`pack` is +5 PASS away and needs, in order: this strip fix (done),
`test_strip_nul`'s other seam, `e.message` being `String?` (`bundle_file_a`), the
`Errno::ENOENT` class name (`file_size`), the endless-range String index
(`str_endless_range_from_zero`), and `to_s(16)` on a boxed integer
(`float_no_fma_contraction`). Each is small; the port lands only when the whole
set is green.

## Conclusion

Landed as a correctness step: gate green, manifest diff 3 programs, no PASS
change. Expected adopted-relative counts unchanged: PASS 988, DIFF 71,
BUILDFAIL 304, REFUSED 6,570.
