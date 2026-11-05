# A 2+-parameter block over a poly receiver auto-splats (1 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 674)
Item: `STATE.md` frontier (10), the BUILDFAIL frontier — the survey's
`too many block parameters (given 2, expected maximum 1)` (`test_issue_2930`).

## First measurement

`[[[1, 2], [3, 0]]].map { |r| r.reject { |a, b| b == 0 } }` emitted

```crystal
r.reject() do |a, b|
  b == 0
end
```

`r` is a block parameter of the outer `map`, so its analyzer type is TY_POLY,
and Crystal's `Array(Array(Int64))#reject` yields ONE value (the pair Array);
two block parameters are an error. Ruby auto-splats that one element across the
two parameters.

The block emitter already has this shape (`splat`) — `do |__cr_elemN|` plus
`a, b = __cr_elemN` — but its condition asks `ty_block_yield(recv_ty, meth, …)`,
which answers nothing for a POLY receiver.

## Change

`cr_emit_block`: the `splat` condition gained the POLY/UNKNOWN case for the
element-yielding iterators (`each`/`map`/`collect`/`select`/`filter`/`reject`/
`filter_map`) when the block has 2+ parameters. A Hash element (a Tuple at run
time) destructures the same way; the existing `sp_masgn_at`/plain-destructure
choice below it is unchanged.

## Validation

* `test_issue_2930` is byte-identical to CRuby (all six lines, including the
  `each_index` rows).
* Manifest delta 9 programs; all were emitted and run: 7 PASS and 2 BUILDFAIL at
  their baseline statuses, with exactly one transition —
  `test_issue_2930` **BUILDFAIL→PASS** — and **0 PASS regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,582 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 277
expected / REFUSED 7,266**. No inventory row (the target was a BUILDFAIL).

## Noted but not taken

`test_local_read_before_widen` (iteration 673's exposure) fails at `b3[0]` where
`b3` is widened `Int64 | String` — Ruby's Integer bit read vs String character
read, i.e. the per-kind dispatch model, not a local nilability fix.
