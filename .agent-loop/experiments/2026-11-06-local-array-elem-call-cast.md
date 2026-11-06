# A local's literal read may select an array element when it is a call receiver

(iteration 786, 2026-11-06)

## Item

`test_user_join_on_block_param` (`undefined method 'join' for Int64
(compile-time type is (Array(String) | Int64))`).

## Measurement

`mixed = [["a", "b"], 1]` (roughly) then `mixed[0].join("-")`: the selected
element is an array literal, but the local-literal cast only accepted user
objects, so the read kept the array's element union. The inline mixed-literal
arm already casts a selected ArrayNode when the read is used as a call receiver
and the call is not `combination`/`permutation`; the local path can use the same
gate. A local bound to the read (the `test_combination_each_spread_value`
shape) must keep the union, or the combination value position DIFFs.

## Change

`cr_fresh_literal_elem_ty`'s LOCAL-literal gate now lets a selected ArrayNode
through when the index READ's parent is a CallNode; the existing ArrayNode
branch then applies its own combinator exclusion. Everything else (a read
bound to a local, or a hash/scalar element outside the previous gates) keeps
the union.

## Result

Manifest delta 6 programs, all re-run: `test_user_join_on_block_param`
BUILDFAIL->**PASS**, byte-identical to CRuby (`[3, 4]`, `["tag"]`, `"a-b"`
twice, `"ab"`, `"1, 2"` — the user `join` dispatch and the builtin array
separator); the other five held. No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,702 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 222 / REFUSED 7,196**.
