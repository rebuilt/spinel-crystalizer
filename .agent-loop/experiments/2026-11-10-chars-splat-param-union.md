# 2026-11-10 — `String#chars` on a destructured block parameter's union

Item: M3, iteration 853. Frontier item (3) of the 852 re-measurement: the
`String#chars` arm missed the emitted union of a DESTRUCTURED block parameter.

## Measured shape

`test_issue_2909` binds a pair block parameter over `[["xy", 1]]`:

```
p [["xy", 1]].map { |s, n| s.chars }
```

`s` is bound by the auto-splat destructure (`sp_masgn_at`), whose emitted type
is the array element union `String | Int64`, while the analyzer leaves it
UNKNOWN. The chars arm's union branch only fired on `cr_value_emitted_union`,
which is false for that shape, so the poly branch emitted
`sp_chars_str(s.chars)` and the `.chars` on the union failed to build.

## Change

- The chars arm's union branch also accepts `cr_local_is_splat_param` (the same
  predicate the `size`/`length` union arm already uses), emitting
  `sp_chars_any`, whose String/SpStr arms answer one-character Strings and whose
  generic arm raises Ruby's NoMethodError (`x.class` renders Int64 for the
  integer arm, which this program never prints).
- `uses_no_method_error` is set with `uses_chars_any` (the helper's generic arm
  names that class).

## Result

`test_issue_2909` BUILDFAIL→**PASS**, byte-identical to CRuby (3 lines: the
destructured `a`/`b` chars, the pair-array map, and the union arm). Manifest
delta is 3 programs; `test_share_strings_boxed_fresh_array_element_arg` held
PASS and `test_paren_arg_fresh_element_shared` held its BUILDFAIL. No PASS
regression, no new DIFF.

Counts at HEAD: PASS **1,772**, DIFF 32, EXITDIFF 2, BUILDFAIL **196**, REFUSED
**7,157** (9,159 programs).
