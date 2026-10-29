# 2026-10-29 — String#chomp / #ord / #chop via CRuby-conformant helpers (+3 PASS)

## Why these names, and a survey caveat worth recording

`scripts/crystal_obstacle_survey.sh` reports the largest *sole-obstacle* bucket
as `method 'X' is not in the Crystal subset` (519). The survey normalizes a
quoted name to `'X'`, so **every** unsupported method name — and its `!` and
`?` variants — collapses into that one bucket. A per-name histogram therefore
has to be rebuilt from the same logs, deduplicating the RAW reason lines:

```
for f in /tmp/exp/methodhist/*.log; do
  ns=$(grep '^spinel-crystal-why: ' "$f" | sort -u | wc -l)
  [ "$ns" = 1 ] && sed -n 's/^spinel-crystal-why: //p' "$f" | head -1
done | sort | uniq -c | sort -rn
```

Recomputed that way the bucket is a long tail: `proc` 31, `method` 38,
`Rational` 30, `class` 22, `Complex` 17, `lambda` 10, `instance_exec` 10,
`encoding` 7, `chomp` 5, `ord` 4, `chop` 1 … (The earlier 45/39/38/24/16/12/10
figures came from the *normalized* dedup and overcount programs that also need
`chomp!`, `strip!` or `lambda`/`proc`.) The parked value models are still the
largest single rungs; the string names are the cheap ones.

## Probe before design

CRuby's `chomp` does not match Crystal's:

| input | Ruby `chomp` | Crystal `chomp` |
|---|---|---|
| `"hello\r"` | `"hello"` | `"hello\r"` |
| `"hello\n\r"` | `"hello\n"` | `"hello\n\r"` |
| `chomp("")` on `"hello\n\n"` | `"hello"` | (no paragraph mode) |
| `chomp("\n")` on `"hello\r\n"` | `"hello"` | `"hello\r"` |

`chomp(nil)` is a **no-op** in CRuby (it does not consult `$/`), `chomp("")`
removes every trailing `"\n"`/`"\r\n"` pair (a lone `"\r"` stays), and the
no-arg form removes `"\r\n"`, `"\n"` or a lone `"\r"`. `String#ord` and
`String#chop` do not exist in Crystal 1.21 at all; `ord` raises
`ArgumentError.new("empty string")` for `""`, and `chop` removes one *character*
after the `"\r\n"` pair rule.

A 95-case matrix (`/tmp/exp/chomp/matrix2.rb` vs `proto.cr`: every `chomp` form,
NUL bytes, multi-byte characters, `ord` on empty / ASCII / 2-byte / 4-byte,
`chop` on empty / ASCII / UTF-8) came out byte-identical, so the helpers were
ported as-is.

## First measurement (reverted shape): helpers on any String receiver

Arm: `sp_str_chomp`/`sp_str_ord`/`sp_str_chop` whenever the receiver is
`TY_STRING`/`TY_STRBUF`. The 12-program family subset gave
**3 PASS / 3 DIFF / 4 BUILDFAIL / 2 REFUSED** — not landable. The failures were
not the helpers:

- `gets().chomp` and `s.lines.first.chomp`: the helper takes `String?` and
  `not_nil!`s it, so a nil call result became a `NilAssertionError` at run time
  (`test_bare_gets_reads_argf`, `test_exception_backtrace_as_condition`; the
  latter crashes earlier still, on `msg.backtrace.join`).
- `test_argf_reads_args` became BUILDFAIL on an unrelated pre-existing gap
  (`ARGF.filename`), i.e. REFUSED→BUILDFAIL.
- `test_i1006`/`test_io_nul_bytes`/`test_poly_string_char_index` became
  BUILDFAIL on other pre-existing gaps (`File#eof?`, `data.size` on a nilable,
  a top-level ivar).

## Landed shape: emit only for a definite, non-call String receiver

`cr_recv_definite_str` accepts a receiver whose static kind is
`TY_STRING`/`TY_STRBUF` and whose expression is not a `CallNode` (a call's
Crystal result can be `String?`: `gets`, `lines.first`, `s[i]`). Locals and
ivars are allowed because `cr_emit_recv` already asserts a declared-nilable
slot. `ARGF#filename` gained a named refusal (it was emitted as
`ARGF.filename()`, a guaranteed build error) so the one program that got past
`chomp` no longer turns REFUSED→BUILDFAIL; it converts
`test_argf_class_no_args` BUILDFAIL→REFUSED instead.

Measured: the 12-program family subset is **3 PASS / 0 DIFF / 0 BUILDFAIL /
9 REFUSED**, and the 67-program sweep of every corpus program mentioning
`.chomp`/`.ord`/`.chop` is **3 PASS / 64 REFUSED, 0 DIFF, 0 BUILDFAIL**. The
three PASSes are `test_issue_3085` (chop, incl. UTF-8), `test_str_ord_empty`
(the ArgumentError text), `test_str_chomp_paragraph_mode` (all chomp forms).
No baselined-PASS program mentions any of the three names (checked against the
baseline), so there is no PASS to regress.

`ord` initially used Crystal's `codepoint_at`, which answers U+FFFD for a
malformed lead byte; the C backend's `sp_utf8_decode` answers *the byte* (Ruby's
BINARY-string answer). The helper now decodes with that rule, which fixes the
`255` case in `test_string_with_embedded_nul` — that program still stays
refused for its `Integer#chr`/`bytesize` gap (a 2-byte UTF-8 `0xc8.chr` where
Ruby builds 1 byte).

Manifest: 3 NEW-EMIT (`test_issue_3085`, `test_str_chomp_paragraph_mode`,
`test_str_ord_empty`), 1 NOW-REFUSED (`test_argf_class_no_args`) — exactly the
programs meant to change. Gate green (build, refusal, manifest, inventory,
ledger).

Expected adopted-relative: **PASS 1,056**, DIFF 71, BUILDFAIL 318, REFUSED
6,494 (from STATE's 1,053 / 319 / 6,496).

## Next

The rest of the chomp/ord family is blocked by *other* first obstacles, not by
the helpers: `chomp!`/`strip!` (the mutable-string model), `Integer#chr`'s
encoding, `ARGF.filename`, `File#eof?`, and the nilable-call receiver
(`gets().chomp`, `s[i].ord`) which needs a nilability fact the emitter does not
carry. Widening this arm is worth doing once that fact exists.
