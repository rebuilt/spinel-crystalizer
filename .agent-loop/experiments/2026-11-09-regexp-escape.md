# 2026-11-09 — Regexp.escape / Regexp.quote (+2 PASS)

## Hypothesis

The refusal frontier's `Regexp` constant bucket (15 sole-obstacle programs) is
not one rung. Classified by the exact construct behind the constant:

- `Regexp.new(p, opts)` / `Regexp::IGNORECASE` — option handling (3 programs,
  needs a runtime option helper).
- `Regexp.last_match`, `Regexp.linear_time?`, `Regexp.try_convert` — separate
  class-method surfaces.
- `Regexp.escape` / `Regexp.quote` — a pure String→String function with a
  small, exactly measurable rule.

The cheapest slice is `Regexp.escape`: two programs
(`test_poly_local_is_a_string_narrow_in_tail_if`,
`test_poly_match_interp_pattern_user_claimed`) and
`test_regexp_escape_control` had it as their ONLY unsupported construct.

## Measurement (CRuby 4.0, live oracle)

```
ruby -e '(32..126).each { |c| s = c.chr; e = Regexp.escape(s); ... }'
```

Safe ASCII set (printed unchanged):
`!"%&',/0-9:;<=>@A-Z_`a-z~`. Everything else printable is backslash-escaped;
space is escaped too. Control bytes use their letter form (`\a \b \t \n \v \f
\r \e`); every other control byte (and 0x7f) is `\xHH` with UPPERCASE hex.
Bytes >= 0x80 (valid UTF-8) pass through unchanged. `Regexp.quote` is the same
function.

## Change

- `cr_emit_call_special`: one-argument `Regexp.escape`/`Regexp.quote` whose
  argument is String-shaped (`cr_value_emitted_string`, `TY_STRING`,
  `TY_STRBUF`) emits the gated `sp_re_escape` helper. A non-String argument
  (`Regexp.escape(1)` is a Ruby TypeError) keeps its previous refusal.
- Prelude (only when `uses_re_escape`): `sp_re_escape_str` implements the
  measured table; overloads for `String` and `SpStr`.

## Build environment (recorded, not the item)

The checkout does not build with the loop box's GCC 16: two pre-existing
pointer typos in `codegen_program_crystal` are errors under
`-Wincompatible-pointer-types` (GCC 14+):

- `cr_emitted_parent(g.c, ...)` passed the `Compiler *` where a `CrGen *` is
  required; fixed to `cr_emitted_parent(&g, ...)`.
- `comp_class_index(&g.c, "TypeError")` passed a `Compiler **`; fixed to
  `comp_class_index(g.c, ...)`.

Both are one-line corrections. The first changes one program's emission
(`test_singleton_parent_object_poly_dispatch`, which exercises the
`respond_to?` per-class table): its ancestry walk now reads the real class
chain. The program was re-run and still PASSes. Manifest delta is exactly that
program plus the three Regexp.escape programs.

## Result

Targeted corpus run over all 16 programs mentioning `Regexp.escape`/`quote`
(`/tmp/re-esc.txt`, 8 jobs):

- `test_poly_local_is_a_string_narrow_in_tail_if` REFUSED→**PASS**
- `test_regexp_escape_control` REFUSED→**PASS** (the control-byte table)
- `test_poly_match_interp_pattern_user_claimed` REFUSED→BUILDFAIL: its next
  seam is `outs[0]` (`["key:...", 1][0]`) handed as a CALL ARGUMENT, where the
  emitter has not cast the selected element, so the callee sees
  `Int64 | String`. Recorded as the follow-up.
- All other 13 keep their previous status.

Manifest delta: 3 new emissions + the one ancestry-table change. No PASS
regression, no new DIFF.

## Conclusion

Land. Counts at HEAD: PASS **1,732**, DIFF 32, EXITDIFF 2, BUILDFAIL 203,
REFUSED 7,190.

Follow-ups the classification named (not this iteration): the mixed-literal
read in CALL-ARGUMENT position (unblocks the escape exposure and others);
`Regexp.new(p, options)` plus `Regexp::IGNORECASE|EXTENDED|MULTILINE` (3
programs); `Regexp.last_match` and `Regexp.linear_time?`.
