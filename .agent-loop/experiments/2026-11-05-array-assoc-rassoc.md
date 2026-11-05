# `Array#assoc`/`#rassoc` through the pair-search helper (3 REFUSED→PASS, 1 exposure)

Date: 2026-11-05 (iteration 719).

## Frontier item

The refusal survey's per-name bucket (the `method 'X' is not in the Crystal
subset` family) led to `Array#assoc`/`#rassoc`, which the emitter refused by name
("Crystal has no pair-search; the pair element shape differs") although the
runtime already carried `sp_assoc_any`/`sp_rassoc_any` for POLY receivers.

## Measurement

Probes showed the existing helper is exactly Ruby's rule for a concrete array
too: it walks the receiver, skips a non-Array element (Ruby's nil), and compares
the pair's FIRST (assoc) or SECOND (rassoc) element with `==`, so a like-typed
pair (`Array(Int64)`) and a mixed one (`Array(String | Int64)`) both match.
`p [[1,2],[3,4]].assoc(3)` / `.rassoc(2)` / `.assoc(9)` were byte-identical.

## Implemented

The named refusal for a concrete Array/object-array receiver became an emission
through `sp_assoc_any`/`sp_rassoc_any` (setting `uses_poly_any_receivers`), for
one argument and no block, when no user method owns the name.

The rejection gate pinned the old refusal (`expect_refuse "Array#assoc"`); that
pin is now stale, so it was removed and the construct moved to the difference
ledger as `expect_agree "array_assoc_rassoc"` (the ledger now reports
agree=108 refuse=19 diverge=2).

## Result

`test_array_assoc_rassoc`, `test_poly_array_assoc` and
`test_typed_array_assoc_nil` REFUSED→**PASS**, byte-identical to CRuby.
Manifest delta 4 programs: the three gains plus one REFUSED→BUILDFAIL exposure
(`test_splat_typed_scalar_into_builtin`, which stops at its own next seam). No
PASS regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
