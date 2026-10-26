# 2026-10-26 — ARGF `gets`/`readlines` nilability and chomping

- Date: 2026-10-26 (driver iteration 3 / loop 44)
- Survey cluster: `undefined method 'size' for Nil` (3 programs), starting with
  `test_argf_reads_whole_lines` (`p ARGF.gets().size()`).
- Hypothesis: one nilability seam for `gets`, plus a missing `readlines`.

## Evidence

Crystal's `ARGF.gets` answers `String?`; the program uses the line as a whole
(`.size`, `[0]`, `[-1]`), which Ruby would only reach when the line is non-nil.
A nil-*checked* site must keep the nilable value, so the fix is gated on the
existing nil-tolerance signal: `cr_maybe_missing` now recognises a no-argument
`gets` (like a missing index read), which makes `line = gets` declare `String?`
exactly when every later read is nil-safe; a nil-intolerant use asserts.

`ARGF.readlines` is not defined on Crystal's `ARGF`; Ruby's readlines is
chomped, which is `String#lines`, so the arm emits `ARGF.gets_to_end.lines`.

## Change

- `cr_maybe_missing`: a no-argument `gets` is a maybe-missing read.
- `cr_emit_call_special`: a nil-intolerant no-argument `gets` on a bare call,
  `ARGF` or `STDIN` emits `….gets().not_nil!`; `ARGF.readlines` (no args)
  emits `ARGF.gets_to_end.lines`.

## Result

- `test_argf_reads_whole_lines` BUILDFAIL → **PASS** (the whole file's lines are
  read intact, including the 9000/16384-byte ones).
- Manifest changed for exactly one program (the target).
- ARGF/gets/readlines 20-file subset: 2 PASS, 18 REFUSED; the only transition is
  the target, `test_file_read_to_eof` stays PASS, every REFUSED stays REFUSED.

## Follow-up

The other two `size for Nil` programs (`test_concat_print_poly_unbox`'s
String#+ sibling cluster) are the poly/String boundary, not `gets`; the
`f.gets` form on a File receiver keeps its existing emission.
