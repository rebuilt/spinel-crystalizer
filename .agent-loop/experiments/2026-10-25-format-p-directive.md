# 2026-10-25 — printf family: `%b`/`%B` vs `%p`

- Date: 2026-10-25 (iteration 20)
- Corpus keys: `test_format_binary`, `test_format_interp_binary`
- Hypothesis: the two printf-unsupported rows share one directive lowering.
- Cheapest discriminating test: emit/build/diff each against live CRuby.

## Result — two different directives

`test_format_binary` needs Ruby's full `%b`/`%B` conversion: Crystal's sprintf
has lowercase `%b` only (the first three lines match) and raises
`Malformed format string - %'B'` on `%B`; the Ruby directive also carries width,
`+`/space/`#`/`-`/`0` flags, precision, the `0b` prefix, and the negative
two's-complement `..` notation with sign-bit zero padding. That is a formatter,
not a directive tweak.

`test_format_interp_binary` aborted at `format("%p", s)`: Crystal's sprintf has
no `%p` directive and raises `Malformed format string - %'p'`. Everything before
it (binary-safe `%s`, precision, width, NUL handling) already agreed, and the
lines after it (interpolation with NUL) were never reached only because of the
abort.

## Chosen item: `test_format_interp_binary`

In the existing format/sprintf arm (which already screens Ruby-only named and
positional directives), the exact one-directive literal `"%p"` with one argument
now emits `(<arg>).inspect`. Ruby's `%p` is precisely the argument's inspect, and
this form needs no width/flag handling. A width or flag around `%p` keeps the
raising path (not modeled).

## Result

- Target: DIFF → **PASS** (all 18 lines; the previously unreached interpolation
  lines already matched once the abort was removed).
- Manifest changed for exactly one program — the target.
- 2-file subset: 1 PASS, 1 DIFF (`format_binary`, unchanged).

## Follow-up

`test_format_binary` remains DIFF: a Crystal `sp_sprintf_binary` (or a full
sprintf port) must implement `%b`/`%B` with Ruby's flags, precision, prefix and
negative `..` notation. That is a runtime formatter item of its own.
