# 2026-10-27 — Time.parse refused by name

Item: `test_time_parse_unread_form` (BUILDFAIL, `wrong number of arguments for
'Time.parse'`).

## Measurement

CRuby's `Time.parse` runs `Date._parse`, which reads free-form dates ("Oct 9
2026", "Fri, 09 Oct 2026 10:23:24 +0200", "10:23", ...). Crystal's `Time.parse`
requires an explicit format.

The test is marked `# spinel: not-cruby` and its `.expected` pins Spinel's
ISO-only behaviour (a `NotImplementedError` naming the form), but the *corpus
oracle is live CRuby*: implementing the ISO-only reader (with the documented
message) made the program emit `read ...` lines for CRuby and print the
NotImplementedError itself — measured as a BUILDFAIL → DIFF, the forbidden
direction. So the call is refused by name instead.

## Change

`cr_emit_call_special` refuses `Time.parse(str)` on the `Time` constant:
"Time.parse (Ruby's Date._parse reads free-form dates; Crystal needs an explicit
format)".

## Result

- `test_time_parse_unread_form`: BUILDFAIL → REFUSED (line 9).
- `test_time_parse` was already REFUSED and stays so.
- Manifest moves exactly that one program; re-run REFUSED. Gate green.
