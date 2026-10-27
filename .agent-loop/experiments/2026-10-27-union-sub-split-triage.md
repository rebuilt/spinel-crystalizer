# 2026-10-27 — `sub`/`split` on a union receiver (triage)

- Date: 2026-10-27 (driver iteration 28 / loop 69)
- Item: the survey's `undefined method 'sub'/'split' for Int64` cluster.
- Hypothesis: a small `sp_str_send2(x, name, a, b)` helper (String/SpStr arms
  call the method; anything else raises Ruby's NoMethodError) at the call site
  would compile the union receivers.
- Outcome: measured, reverted; the detection needs the EMITTED type, which the
  analyzer does not carry. Parked in `BLOCKERS.md`.

## What was tried

- Added `sp_str_send2` with String/SpStr/fallback overloads and emitted it for
  `sub`/`split` (2 args) when `comp_ntype(recv)` is `TY_POLY`/`TY_UNKNOWN`.
- Also added a `.not_nil!` for `Exception#message` in receiver position (the
  `test_cmp_two_elem_reads` shape: `e.message().sub(...)`; Crystal's
  `message` is `String?`).

Measured:

- `test_cmp_two_elem_reads`: BUILDFAIL → **DIFF**. It builds, then crashes
  inside Crystal's own `crystal/system/unix/time.cr:42` (Index out of bounds)
  before printing anything — a separate stdlib-facing issue in that program.
- `test_boxed_split_regexp_limit` (`s = [+"a1b...", 1][0]`) and
  `test_poly_recv_string_shortcut_beside_class_method` (`...| Int64 | String`):
  still BUILDFAIL. The receiver's analyzer type is *String*, not poly; the
  emitted union comes from indexing a mixed array literal (`[... , 1][0]`), so
  `comp_ntype` cannot select the helper. The helper was never emitted for them.

## Conclusion

The union is an EMITTED-type property (a mixed literal element, a call whose
Crystal return is a union), not an analyzer TyKind. Selecting the runtime
dispatch needs a codegen-side "this expression's Crystal type is a union" fact —
the same missing piece as the poly/union boundary. Parked with the unblock:
track emitted union-ness for mixed-literal index reads (`[+str, int][0]`) and
method results, then route the string-name calls through `sp_str_send2`;
measure `poly_recv*`/`boxed_split*`/`cmp_two_elem*`.

Everything was reverted; no source change this iteration.
