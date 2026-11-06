# `instance_variable_get` through a per-class reader and a union overload

(iteration 781, 2026-11-06)

## Item

The boxed/union `instance_variable_get` cluster:
`test_poly_ivar_get_nil_bool` (`undefined method 'instance_variable_get' for K
(compile-time type is (K | S))`), plus the `computed_ivar_get_*` siblings.

## Measurement

Crystal's ivars are private, so a call reaching a union of user classes has no
common method. Ruby's semantics measured first: `instance_variable_get(:@x)`
answers the ivar (nil when unset), and a STRUCT's members are NOT ivars —
`S.new(1).instance_variable_get(:@flag)` is nil while `K.new(false)` answers
false. Crystal's overload resolution DOES dispatch on a union argument member by
member (verified), so a free-function overload per class plus a generic nil
answer reaches all kinds.

## Change

- A pre-scan (before class emission) sets `g.uses_ivar_get` when the program
  calls `instance_variable_get` with one Symbol argument.
- Every emitted non-Struct class with ivars (own or non-Struct ancestors) gets
  `def sp_ivar_get(name : Symbol) : SpValue`, a case over its ivar names
  answering `sp_box(@ivar)` and `SpValue.new(nil)` otherwise.
- Top-level free overloads `sp_ivar_get(v : <Class>, name : Symbol)` call the
  class's reader, and a generic `sp_ivar_get(v, name : Symbol)` answers nil for
  every other kind (scalars, containers, Structs — whose members are not ivars).
- The call site emits `sp_ivar_get(recv, sym)` for a one-argument
  `instance_variable_get` with a Symbol argument.

## Result

Manifest delta 7 programs, all re-run: **4 gains** —
`test_computed_ivar_get_direct` (REFUSED→PASS),
`test_computed_ivar_get_self` (REFUSED→PASS), `test_computed_ivar_get_poly`
(BUILDFAIL→PASS), `test_poly_ivar_get_nil_bool` (BUILDFAIL→PASS) — plus one
recorded REFUSED→BUILDFAIL exposure (`test_ivar_reflection_object_wide_super`);
`test_poly_ivar_fetch_block` (needs `instance_variable_set` on a dynamic name)
and `test_poly_ivar_slice_bound` held BUILDFAIL. No PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,692 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 226 / REFUSED 7,207**.
