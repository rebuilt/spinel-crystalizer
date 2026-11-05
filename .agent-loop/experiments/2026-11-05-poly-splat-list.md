# A poly/nilable array-literal splat spreads through a runtime dispatch (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 720).

## Frontier item

The 719 exposure `test_splat_typed_scalar_into_builtin`: a CALL splat expands to
an array literal `[*(k)]`, and Crystal's `*scalar` does not compile
(`undefined method 'each' for Int64`). Ruby spreads an Array's elements, nil as
nothing and any other value as itself.

## Implemented

The array-literal splat arm now distinguishes:
* a DEFINITE non-nil scalar source → the one-element literal `[e]` (Ruby's
  `*3` is `3`);
* a poly/unknown or nilable source → `*(sp_splat_list(e))`, a new gated helper
  with three overloads: `Array` answers itself, `Nil` answers `[] of NoReturn`,
  and any other `T` answers `[e]` (Crystal resolves the union at run time);
* an array source keeps Crystal's own `*(e)`.

The helper is appended only when used (`uses_splat_list`).

## Result

`test_splat_poly_in_array_literal` BUILDFAIL→**PASS**, byte-identical to CRuby.
Manifest delta 4 programs: the gain, `test_splat_typed_scalar_into_builtin`
(still a REFUSED→BUILDFAIL exposure — its call-splat path now stops at
`first(*nil)`'s SpValue argument), and two splat programs whose emission changed
without a status move (`issue_3064`, `array_literal_minmax_splat` re-ran at their
baseline status). No PASS regressions, no new DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
