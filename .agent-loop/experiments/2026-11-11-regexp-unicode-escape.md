# Iteration 23 (loop) / 904: `test/regexp_unicode_escape` — Ruby's `\u` codepoint escapes

## Hypothesis

`test/regexp_unicode_escape` (baseline BUILDFAIL) stops at
`invalid regex: PCRE2 does not support \F, \L, \l, \N{name}, \U, or \u at 2`.
Ruby's `\uHHHH` and `\u{...}` name CODEPOINTS; PCRE2 has no `\u` escape at all.
The program has TWO seams: the regexp LITERALS (`/\u{3042}/`, `/\u{61 62}+/`,
`/[\u{61 62}-z]/`) and a tail block that feeds `"\\u"`, `"\\u6"`, `"\\u{}"`,
`"\\u{ }"`, `"\\u{d800}"`, `"\\u{110000}"`, `"\\u{0000061}"`,
`"\\u{61,62}"` to `Regexp.new(src)` in a LOOP VARIABLE (so the compile-time
literal-error arm of iteration 573 cannot apply).

## Measurements

### 1. CRuby's rules (`/tmp/exp/reu/p4.rb`, `p5.rb`)

```
"\u"          RegexpError "too short escape sequence: /\u/"
"\u6"         RegexpError "invalid Unicode escape: /\u6/"
"\u12"        RegexpError "invalid Unicode escape: /\u12/"   ("\u12345" is VALID:
                                                              0x1234 then "5")
"\u{}"        RegexpError "invalid Unicode list: /\u{}/"
"\u{ }"       RegexpError "invalid Unicode list: /\u{ }/"
"\u{61,62}"   RegexpError "invalid Unicode list: /\u{61,62}/"  (the list separator
                                                              is WHITESPACE, not ",")
"\u{d800}"    RegexpError "invalid Unicode range: /\u{d800}/"  (surrogate)
"\u{110000}"  RegexpError "invalid Unicode range: /\u{110000}/"
"\u{0000061}" RegexpError "invalid Unicode range: /\u{0000061}/" (7 digits)
"\u{10FFFF}"  ok; "\u{ 61}" and "\u{61 }" are ok (leading/trailing whitespace)
"\u{61 62}"   ok, and expands to the TWO characters "ab" (so `/\u{61 62}+/`
              matches "abb" with `+` on the "b")
"\u{2e}"      a LITERAL dot (not the wildcard); "\u{2a}" a literal star;
              "\u{5c}" a literal backslash — the expansion must escape the
              metacharacter it produces
```

The engine (iteration 573's `sp_re_literal_error`) already answers exactly these
texts for a `Regexp.new("literal")` — verified by emitting `lit.rb`:
`raise(SpNamedError.new("RegexpError", "invalid Unicode escape: /\u6/"))` and
`"invalid Unicode range: /\u{d800}/"` match CRuby byte for byte. So only the
VALID sequences have to be rewritten; the literal error path needed no change.

### 2. The emitted pattern

`bin/spinel --target crystal test/regexp_unicode_escape.rb -S` emits the raw
`\u` text inside Crystal regexp literals (`/\u{61 62}/`) and
`Regex.new(src)` in the tail. Crystal raises `ArgumentError` for the tail's
invalid patterns, so `e.class` printed `ArgumentError` where CRuby prints
`RegexpError` — the tail is a second seam, not just the literals.

### 3. Hand-patched proof (before touching the emitter)

`/tmp/exp/reu/hand.cr`: the four literals expanded by hand (`/あ/`, `/ab+/`,
`/[ab-z]/`) plus a Crystal `sp_re_unicode` (byte scanner, codepoint -> UTF-8 with
the metacharacters escaped) and `sp_regexp_new_any` (translate, then
`Regex.new`, rescuing `ArgumentError` into `SpNamedError("RegexpError", …)`).
`diff -u test/regexp_unicode_escape.rb.expected hand.out` → **IDENTICAL**, and a
standalone probe of the translator reproduced every CRuby verdict above
(invalid forms raise with Ruby's text; `\u{2e}` matches only ".", `\u{2a}` only
"*", `\u{5c}` only "\", `\u{ 61}` = "a").

## Landed

* `cr_re_rewrite_unicode` + `cr_re_put_cp`: expand `\uHHHH` / `\u{...}` to UTF-8
  with regex metacharacters escaped. Hooked into `cr_emit_regex_pat` (regexp
  literals, `esc_slash` for the Crystal delimiter) and into the
  `Regexp.new("literal")` arm after the engine error check.
* `sp_regexp_new_any` + `sp_re_unicode`, gated on `g->uses_regexp_new_any`: the
  computed-pattern fall-through emits the helper; it raises Ruby's
  `RegexpError` (with Ruby's text for an invalid `\u`, and Crystal's own message
  for any other pattern PCRE2 rejects) and sets `uses_named_error`.
* A pre-scan mirroring the emitter's condition (one argument, not a
  `StringNode`, not `TY_REGEX`) so only an affected program carries the helper.

## Result

Manifest delta is exactly NINE programs: the target (BUILDFAIL→PASS) plus eight
baselined PASSes that reach the same helper through a computed `Regexp.new`
(`test_interp_call_arg_root`, `test_poly_local_is_a_string_narrow_in_tail_if`,
`test_regexp_escape_control`, `test_regexp_local_if_else_union`,
`test_regexp_lookbehind_alternation`, `test_regexp_many_character_classes`,
`test_regexp_matchdata_caps`, `test_regexp_new_literal`). All nine re-ran through
`scripts/crystal_corpus.sh`: **9 PASS**, no transition beyond the target.
Gate green. Counts at HEAD: PASS **1,823** / DIFF 31 / BUILDFAIL **154** /
REFUSED 7,150.

Residual: `\F`, `\L`, `\l`, `\U` and `\N{name}` (the rest of PCRE2's rejected
escape list) are NOT translated; no corpus program reaches them through a
pattern, and each would need its own measured Ruby reading first.
