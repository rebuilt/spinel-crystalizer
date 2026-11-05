# String transforms on a union receiver

Iteration 640 (2026-11-04), M3 item: the BUILDFAIL row
`poly_recv_str_transform_class_method` (and a bonus REFUSED→PASS).

## Hypothesis

`value = options.fetch(:protocol, "http")` is a `Hash(Symbol, Int64|String)`
read, so `value` emits as `Int64 | String`; `value.sub(…)` and its siblings had
no single Crystal method on the union and failed to build. Ruby's value is a
String at every site here.

## Commands and probes

```
bin/spinel --target crystal test/poly_recv_str_transform_class_method.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/poly_recv_str_transform_class_method.rb > ref.out; diff -u ref.out got.out
```

Crystal has `sub`/`gsub`/`tr`/`squeeze`; `delete_prefix` is `lchop`.

## Change

A poly/union receiver's `sub`/`gsub`/`tr`/`squeeze`/`delete_prefix` (with one
or two plain-String arguments, no block) routes through a gated `sp_strx_any`:
the String arm uses Crystal's spellings, anything else raises Ruby's
NoMethodError. Arguments that are mutable SpStr or a Regexp keep their own path
— the first version of the arm misrouted a user class's `squeeze(value)` with an
SpStr argument (`test_share_strings_builtin_fallback_arguments` regressed to
BUILDFAIL) and a Regexp `sub`; restricting the arguments to plain `TY_STRING`
values restored that PASS and left the Regexp program refused.

## Result

Manifest delta is 2 programs: the target **BUILDFAIL→PASS** and
`test_poly_recv_string_shortcut_beside_class_method` **REFUSED→PASS**;
`test_share_strings_builtin_fallback_arguments` is unchanged (still PASS), the
Regexp program stays refused, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,552 / DIFF 37 /
BUILDFAIL 293 / REFUSED 7,275**.
