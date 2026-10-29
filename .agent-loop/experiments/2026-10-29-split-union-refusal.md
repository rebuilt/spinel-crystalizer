# `String#split` on a union receiver: a named refusal

Date: 2026-10-29 (iteration 241)
Frontier item: the build-fail survey's largest cluster —
`undefined method 'split' for Int64 (compile-time type is (Int64 | String))`,
3 programs.

## Hypothesis

`String#split` on a receiver whose emitted type is a union containing a scalar
has no Crystal form: the arm without a `split` method rejects the call at compile
time, and Ruby would raise `NoMethodError` at run time. A named refusal is the
honest answer, like the other per-receiver-shape refusals.

## Experiment 1 — the first cut was too broad

The refusal was written as "receiver type is TY_POLY/TY_UNKNOWN or an emitted
union", which caught 8 programs. Four of them are baselined PASS
(`test_issue_3164`, `test_poly_recv_class_value_array_join`,
`test_poly_recv_class_value_split_limit`,
`test_share_strings_builtin_fallback_arguments`) — a hard-stop regression.

`test_issue_3164` explains why: `"a=b\nc=d".each_line.each_with_object({}) do |
raw, config | key, value = raw.split("=", 2)`. The analyzer types the block
parameter `raw` as poly, but the EMITTED Crystal value is a `String` (Crystal
infers it from `each_line`), so the native `raw.split("=", 2)` builds and passes.
`TY_POLY` is not the same question as "the emitted value is a union".

## Experiment 2 — narrow to the emitted union

`cr_value_emitted_union(g, recv)` is the right predicate: it asks whether the
emitted expression is a real Crystal union. With it (plus
`!cr_any_method_named("split")`, so a program-defined `split` is never claimed),
the manifest delta is exactly three programs, all baselined BUILDFAIL:

```
test_boxed_split_regexp_limit
test_share_strings_boxed_fresh_array_element_arg
test_string_split_empty_separator_limit
```

Corpus run over the three: **BUILDFAIL → REFUSED** with the line-anchored reason
"String#split on a union receiver that can hold a non-String value (Crystal's
String#split has no form on that arm)". 0 PASS lost, no new DIFF.
(`test_split_nil_poly_receiver` shares the error text but its receiver is not an
emitted union, so it stays a BUILDFAIL — noted, not claimed.)

## Result

Expected at HEAD: **PASS 1,114**, DIFF 71, BUILDFAIL 335, REFUSED 6,417.
