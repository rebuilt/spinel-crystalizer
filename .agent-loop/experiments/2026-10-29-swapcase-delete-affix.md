# 2026-10-29 — `String#swapcase` and `delete_prefix`/`delete_suffix` (+2 PASS)

## Probes first

- Crystal's `Char#uppercase?`/`#downcase`/`#upcase` are Unicode-aware and match
  Ruby for the corpus's cases: `"Hello World"`, `"aBcDeF 123"`, `"MixedÄcase"`,
  `"àÉ"`, `"aßet".upcase -> "ASSET"`, `"ĉĝĥ".upcase -> "ĈĜĤ"`,
  `"äöü".capitalize -> "Äöü"`. So `swapcase` is
  `each_char { |c| io << (c.uppercase? ? c.downcase : c.upcase) }`, exact.
- Ruby's `String#delete_prefix`/`#delete_suffix` are Crystal's
  `lchop`/`rchop`: probed for a matching affix, a non-matching one (answers the
  receiver unchanged), an empty affix and an empty receiver — all agree.

## Landed

- a gated `sp_str_swapcase` helper (String? and SpStr overloads) plus an arm
  for the 0-argument form; the *option* forms (`swapcase(:turkic, ...)`) keep
  their refusal;
- an arm translating `delete_prefix`/`delete_suffix` to `lchop`/`rchop` for a
  String/StrBuf receiver with a String argument (Ruby raises TypeError for a
  non-String affix, so the arm is keyed on the argument type).

## Measured

All 42 corpus programs mentioning the three names:

| old → new | programs |
|---|---|
| REFUSED → PASS | 2 (`test_unicode_case_latin1`, `test_string_case_delete_affix`) |
| anything → worse | 0 |

The other two `swapcase` programs (`string_case_map_options_*`) stay refused:
they pass Turkic/Lithuanian option symbols, whose mapping Crystal's Char case
tables do not model. Manifest: exactly those two NEW-EMIT.

Expected adopted-relative: **PASS 1,085**, DIFF 70, BUILDFAIL 349, REFUSED
6,433.
