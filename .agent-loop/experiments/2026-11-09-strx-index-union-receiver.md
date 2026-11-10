# 2026-11-09 — `[]`/`slice` on a maybe-String union (and Symbol) receiver

Item: M3, iteration 838. Frontier item (2): the 836 exposure's seam,
`test_boxed_string_regexp_index` (a Regexp index/slice on a union receiver).

## Measured oracle (CRuby 4.0.9)

- `"abc"[/b/]` → the first match String or nil, and it RECORDS `$~` (a miss
  records nil, clearing a previous match).
- `"abc"[/b(c)/, 1]` → the n-th group of the first match; a miss or an
  out-of-range group → nil.
- `"abc"[i]` / `[range]` → one-char String / slice, nil out of range.
- `Symbol#[]` (Ruby 3.2+) behaves as the Symbol's String: `:hello[/l+/]` → "ll",
  `:hello[1..2]` → "el".

## Change

- A gated `sp_strx_index` helper (flag `uses_strx_index`) dispatches by runtime
  kind: Array/Hash keep the old `x[key]` read, String/SpStr/Symbol answer
  Ruby's String index, anything else raises Ruby's NoMethodError in a
  `SpNamedError`; `sp_strx_str` handles Int/Range/String via `sp_str_at` and a
  Regexp by matching and RECORDING the attempt in the SpLM slot;
  `sp_strx_match` is Ruby's `[regexp, n]`.
- The existing maybe-SpStr one-arg `[]` arm now emits `sp_strx_index` (Array/Hash
  arms preserve the previous behavior), a new two-arg `[]` arm claims the
  `[regexp, n]` shape, and a Symbol receiver (`srt == TY_SYMBOL` or a local
  whose fresh-literal element is a Symbol) takes the String index. The Symbol
  arm requires that the program defines no `[]` method — a reopened `Symbol#[]`
  must keep its own method, and `cr_user_method_ok` does not reach a reopened
  builtin class (that gate was added after `test_symbol_reopen_string_names`
  regressed PASS→DIFF in the first attempt).
- `sp_slice_any` (the gated poly receiver helper) gains a generic String/Symbol
  dispatch arm for `slice`, which is `[]` on a String.

## Result

`test_boxed_string_regexp_index` REFUSED→**PASS**, byte-identical to CRuby
(13 lines: the four index shapes, the `$~`/`$1` reads, the group form, the
Symbol receiver). Manifest delta is 35 programs; all re-ran (27 PASS, 8
BUILDFAILs held) and the only transitions are this gain and iteration 834's
`test_boxed_start_with_regexp` (already at HEAD). No PASS regression, no new
DIFF, no recorded exposure left.

Counts at HEAD: PASS **1,756**, DIFF 32, EXITDIFF 2, BUILDFAIL **198**, REFUSED
**7,171** (9,159 programs).
