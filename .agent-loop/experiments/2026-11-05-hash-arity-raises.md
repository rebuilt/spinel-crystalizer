# Hash wrong-arity raises for a splatted call (implemented, measured, REVERTED — regressions)

Date: 2026-11-05 (iteration 693) — no source change.

## Implemented

`test_splat_builtin_predicate_family` fails at compile time where Ruby raises at
run time: a splatted `Hash#delete(*[a, b])` / `Hash#[](*[a, b])` expands to two
arguments and Crystal's own methods reject the extra one. Ruby answers
`ArgumentError: wrong number of arguments (given N, expected 1)`, so an arm was
added emitting that raise for a Hash receiver whose `delete`/`[]`/`fetch`/`key?`
call has a count other than one.

## Measured — REGRESSIONS, reverted

Manifest delta 14 programs, and the first subset run showed **eleven
PASS→DIFF regressions** (`test_empty_hash_key_context`,
`test_hash_fetch_block_nil_int_key`, `test_hash_fetch_keyerror`,
`test_hash_fetch_keyerror_message`, `test_hash_literal_conditional_receiver_key`,
`test_issue_3028`, `test_poly_arg_int_keyed_hash`,
`test_poly_hash_fetch_with_default`,
`test_poly_recv_string_shortcut_beside_class_method`,
`test_poly_recv_str_transform_class_method`,
`test_yield_receiver_builtin_hash_pair_enumerable`), plus two
REFUSED→BUILDFAIL exposures.

The cause is immediate: `Hash#fetch(key, default)` legitimately takes TWO
arguments — the arm's "count other than one" rule is wrong for `fetch`, and the
same blanket rule evidently misfires for other shapes the emitting paths already
lower (the eleven programs include fetch-with-default, error-message and
dynamic-key sites). A correct version needs a per-name arity table (Ruby's
`[]`/`key?` are 1, `fetch` is 1..2, `delete` is 1) instead of one rule.

Reverted; the tree is at HEAD. Recorded so the next attempt starts from the arity
table rather than a blanket count.

## State

Tree at HEAD (`059105d2e`), gate green (manifest PASS, inventory PASS at 32
rows). Counts unchanged: **PASS 1,592 expected / DIFF 32 / BUILDFAIL 274
expected / REFUSED 7,259**.
