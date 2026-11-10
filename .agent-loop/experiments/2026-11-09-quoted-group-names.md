# 2026-11-09 — Ruby group names PCRE2 cannot spell (1 REFUSED→PASS)

Item: M3, iteration 833. Frontier item (3), the second 832 exposure:
`test_regexp_quoted_named_group` (REFUSED→BUILDFAIL at 832).

## Measured oracle (CRuby 4.0.9)

- Ruby's `(?<name>…)` accepts almost any character in the name:
  `/(?<a'b>x'y)/` is legal and `$~[:"a'b"]` answers the group. PCRE2 accepts
  only `[A-Za-z0-9_]` and no digit-leading name (`syntax error in subpattern
  name`).
- `(?'name'…)` with a plain name is accepted by both engines (no rewrite).
- With ANY named group in the pattern, Ruby's MatchData contains ONLY the
  named groups plus the whole match: `"ab".match(/(a)(?'b'b)/).to_a` is
  `["ab", "b"]` and `#size` is 2 (not 3), `#length` is the same count, and a
  numeric index counts only the named groups. Crystal's MatchData always counts
  every group, so `#size` needed the name-table rule.

## Change

- `cr_emit_regex_pat` rewrites a group DECLARATION whose name PCRE2 cannot spell
  to the same length-safe map (every invalid byte → `_`, a digit-leading name
  prefixed with `g`), and applies the same map to a `\k<name>` / `\k'name'`
  backreference. Lookbehind `(?<=`/`(?<!` is not a name; a valid name is copied
  byte-identically.
- `sp_md_name` applies the same map at run time (`sp_md_sanitize`), so
  `$~[:"a'b"]` finds the sanitized group, and still reports Ruby's IndexError
  with the ORIGINAL name.
- `sp_len_any` gains a `Regex::MatchData` arm: `size`/`length` is
  `1 + name_table.size` when the pattern has named groups, otherwise Crystal's
  group count — Ruby's rule measured above.

## Result

`test_regexp_quoted_named_group` REFUSED→**PASS**, byte-identical to CRuby
(every line, including the three `RegexpError` rescues). Manifest delta is 61
programs (every `sp_len_any` / `sp_md_name` user re-emits the helper blocks);
all 61 re-ran: 53 PASS and 8 BUILDFAILs held, the target the only new
transition. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,750**, DIFF 32, EXITDIFF 2, BUILDFAIL **199**, REFUSED
**7,176** (9,159 programs).
