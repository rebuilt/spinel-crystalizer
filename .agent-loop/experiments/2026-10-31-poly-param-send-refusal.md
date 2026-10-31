# Iteration 368: a call on a polymorphic parameter is refused by name (2 BUILDFAIL→REFUSED)

## Hypothesis

`test_array_transpose_nil` calls `a.transpose` on a parameter used with `[1]`,
`nil` and `[]`. The emitter treats a poly local as a boxed `SpValue`
(`cr_recv_boxed` answers 1 for `CR_POLY_LOCALS && cr_is_poly(type)`), so the
no-argument dispatch arm emitted `sp_send_any(a, "transpose")` — but a
PARAMETER is emitted unannotated and Crystal specializes it per call site, so
the receiver is the concrete call-site type:

```
expected argument #1 to 'sp_send_any' to be SpValue, not Array(Int64)
```

## Experiments

1. Dropping the `sp_send_any` arm for such a receiver only moves the error: the
   generic emission is `a.transpose()` on `Array(Int64)`, whose Crystal
   `Array#transpose` needs `Array(Array(T))`; and Ruby raises TypeError for
   `[1].transpose`, NoMethodError for `nil.transpose`, and answers `[]` for the
   empty array — three different answers that a single emitted body cannot give.
2. The runtime seam `sp_send_any` has no container arm (only SpObject arms), so
   the boxed dispatch cannot take an Array either; adding one is the parked
   boxed-dispatch/container rung.

## Result

The call is now refused by name at the offending line ("a call on a polymorphic
parameter (Crystal specializes the parameter per call site, so the boxed
dispatch seam cannot take it)"). Manifest delta is two programs, both
BUILDFAIL→**REFUSED**: `test_array_transpose_nil` and
`test_dup_untyped_index_write_shape` (the latter reaches the same arm through
its `dup` of an untyped receiver). No PASS change, no regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A no-argument call on a poly parameter is named instead of shipped as a build
error; the arm keeps its `SpValue` behaviour for a genuinely boxed local
(registered in `boxed_locals`).

Expected at HEAD: PASS 1,252, DIFF 66, BUILDFAIL 301, REFUSED 6,318.
