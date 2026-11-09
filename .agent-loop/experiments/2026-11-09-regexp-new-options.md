# 2026-11-09 — Regexp.new(pattern, options) and the option constants (+3 PASS)

## Hypothesis

The `Regexp`-constant refusal bucket's second slice is the option surface: a
two-argument `Regexp.new(p, opts)` (the emitter only handled one argument) and
the `Regexp::IGNORECASE|EXTENDED|MULTILINE` value constants (refused by the
missing-constant table). Three sole-obstacle programs need it.

## Measurement

CRuby's rule for the second argument, read from the expected files and probed:

- `nil` / `false` → 0; `true` → 1 (`IGNORECASE`); an Integer → the bitmask
  1 = IGNORECASE, 2 = EXTENDED, 4 = MULTILINE.
- A String carries flag LETTERS: `i`, `x`, `m`, in any order and repeated; the
  empty string is 0; any other letter is
  `ArgumentError: unknown regexp option: <letter>`.

Crystal's own `Regex::Options` values differ (`IGNORE_CASE` 1, `MULTILINE` 6
— it includes DOTALL — and `EXTENDED` 8), so a conversion is required. The
the-program `Regex#ruby_options` shim already maps back (1/2/4), and Crystal's
`Regex#inspect` prints Ruby's `/a/mix` order (probed with 7 → `/a/mix`).

## Change

- `cr_const_remap`: `Regexp::IGNORECASE`/`EXTENDED`/`MULTILINE` emit the RUBY
  integers 1/2/4.
- `cr_emit_call_special`: a two-argument `Regexp.new`/`Regexp.compile` with a
  String-shaped pattern emits `sp_regexp_new(pattern, options)`.
- Prelude (gated on `uses_regexp_opts`): `sp_regexp_new_s` implements the rule
  above and converts the bits to Crystal's enum (`Regex::Options.from_value`);
  `String` and `SpStr` overloads.

## Result

Manifest delta is exactly 5 programs; a targeted corpus run reports:

- `test_issue_3055` REFUSED→**PASS** (constants and integers)
- `test_regexp_many_character_classes` REFUSED→**PASS**
- `test_regexp_new_options_string` REFUSED→**PASS** (letters and the
  ArgumentError text)
- `test_regexp_new_from_regexp_source` REFUSED→BUILDFAIL (exposure): its next
  seam is `Regexp.new(regexp)` copying a Regexp's source — `Regex.new(r)` rejects
  a `Regex` argument.
- `test_regexp_literal_encoding_options` keeps BUILDFAIL (emission only).

`test_regexp_new_options_arg` still refuses: its destructured block parameter
`s` is emitted as `String?` by `sp_masgn_at`, so the two-argument arm does not
claim it; that is the recorded follow-up (a nilable-pattern arm with Ruby's
TypeError on nil).

No PASS regression, no new DIFF.

## Conclusion

Land. Counts at HEAD: PASS **1,736**, DIFF 32, EXITDIFF 2, BUILDFAIL 203,
REFUSED 7,186.
