# A multi-assign from a call whose body is one array literal takes the
# element types

(iteration 770, 2026-11-06)

## Item

`test_issue_2924`:
`undefined method 'map' for Int64 (compile-time type is (Array(Array(…) |
Int64 | Nil))` — twice: `total, chosen = k` and `s, n = pair`, where `k` and
`pair` are zero-argument methods whose whole bodies are array literals.

## Measurement

The non-literal-RHS multiple-assignment arm hoists the call and reads each
target through `sp_masgn_at`, whose answer is the array's element union. Ruby
binds `chosen` to the second element of the literal (`[[1,2,3],[4,5,6]]`), so
`chosen.sum { |_u,_v,w| w }` and `s.upcase` fail only because the emitted local
keeps the union. The callee's body is statically one ArrayNode, so the selected
element of each in-range target is known.

## Change

`cr_call_literal_array` resolves a zero-argument self/bare call to a user
method whose single body expression is an ArrayNode. In the `sp_masgn_at` arm,
every target whose selected element is concrete in a MIXED literal is emitted
`sp_masgn_at(tmp, i).as(T)` instead of the union plus `.not_nil!`:
`cr_masgn_elem_cast` maps a scalar kind directly, wraps an array element's
mapped kind in `Array(…)`, and reads a nested array literal's own element type
(`cr_lit_array_ty`) when the analyzer left it poly; a hash literal uses its own
key/value kinds. A homogeneous literal already narrows and is untouched; an
out-of-range target keeps the existing nil/`not_nil!` rule.

## Result

Manifest delta exactly ONE program: `test_issue_2924` BUILDFAIL->**PASS**,
byte-identical to CRuby (`5`, `[[1, 2, 3], [4, 5, 6]]`, `9`, `"A"`, `8`). No
PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory
PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD
expected: **PASS 1,681 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 236 / REFUSED 7,208**.
