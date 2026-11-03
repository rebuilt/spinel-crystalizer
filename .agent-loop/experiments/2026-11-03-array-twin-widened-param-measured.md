# 2026-11-03 — the array twin of the widened-parameter call site: measured and REVERTED (no change)

Iteration 537. Frontier: STATE's item (5), `Array(Int64)#push` given a String
(`test_push_through_boxed_param_into_literal`) — the array twin of iteration
534's hash rung.

## What was built and measured

The 534 scan was extended to arrays: for every call, when the callee parameter's
type is `TY_POLY_ARRAY` and the callee BODY pushes into it
(`cr_callee_pushes_into_param`: `<<`/`push`/`unshift`/`insert`/`concat`/`[]=` on
that parameter, in the callee's scopes), the argument's array literal is emitted
`[sp_box(e), …]` (crystal infers `Array(SpValue)`) and a literal-backed local is
pinned into `poly_arrays`, so its stores and reads box the element. A splat
element keeps the old spelling.

Result: emission manifest delta exactly 2 programs, and **both stay BUILDFAIL**
— no status move at all:

    [ab] callee=f   p=o ptype=poly       pushw=0 at=poly_array   <- skipped
    [ab] callee=set p=o ptype=poly       pushw=0 at=poly_array   <- skipped
    [ab] callee=u   p=o ptype=poly_array pushw=0 at=poly_array   <- boxed
    [ab] callee=w   p=o ptype=poly_array pushw=1 at=int_array    <- boxed

`f(o) = o.push("Z")` has two call sites with different array kinds (`[1]` and
`%w[a]`), so its parameter collapses to the poly SCALAR (`ptype=poly`) — the same
collapse the hash family hit at iteration 535 — and:
- the scan's `TY_POLY_ARRAY` gate skips it, and
- even if the argument were boxed, the body's `o.push("Z")` is emitted RAW, so
  `Array(SpValue)#push(String)` would not compile.

Only the single-kind parameters (or a push already routed through
`sp_store_insert_any`) box, and none of them makes its program pass.

## Conclusion

This is the same model blocker as the hash family, now with a measured array
side: a widened parameter needs ONE emitted spelling (annotate `Array(SpValue)`,
box every call site, and route the body's own pushes/stores through
`sp_store_any`). `BLOCKERS.md` gains the row; the change was reverted and the
tree is at HEAD.

Gate green (`JOBS=12`). Counts unchanged: **PASS 1,478 / DIFF 85 (0 fixable) /
BUILDFAIL 311 / REFUSED 7,283**. Next: the driver's full run should confirm those
counts; the remaining frontier is the boxed-container model (now blocking both
container families), the ivar gap residual, and union dispatch (which
`IO#readpartial` also needs).
