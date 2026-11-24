# 2026-11-24 (n80) — discriminating the proc gate's `polyparam` bucket

Item (the driver's assignment): the proc gate's biggest remaining sub-shape is a
proc/lambda literal with a PLAIN required-parameter list whose parameter the
emitter cannot map (`cr_proc_params` → `cr_map_type` answers 0) — 326 sites in
181 programs, 32 of them that program's ONLY obstacle. Decide which of two
causes it is, per site:

* (a) a `.call` argument whose value is BOXED (`SpValue`), or
* (b) disagreeing / absent call sites.

If (a), the item belongs to the parked boxed-value/boxed-container model; if
(b), a per-call-site spelling is a bounded rung.

## Method

Temporary census in the emitter (added, measured, then reverted before the
commit): `cr_pp_trace`, called from `cr_proc_params` under
`SPINEL_PP_TRACE=1`, prints for every unmappable plain-list parameter the
parameter name, the analyzer kind of the block-local write of that name, and —
for every call site of the proc local — the argument's node type, analyzer type,
`cr_node_is_spvalue` answer, and `cr_map_type` answer. Plus an
`SPINEL_IV_TRACE` print in the "an instance variable with a poly/unknown type"
refusal arm, for the second bucket (below).

    SPINEL_PP_TRACE=1 bin/spinel --target crystal -S <prog> 2>&1 | grep PP
    for p in $(cat /tmp/exp/n80/polyparam.txt); do ... done   # 181 programs

## Result — the cause is (a), boxed arguments

Aggregated over the 181 programs, 352 traced sites:

* **130 of 163 sites with an argument** are a boxed kind: `poly_array` 59,
  `poly` 57, `poly_poly_hash` 14, `proc` 7, `nil` 5, `io` 4, `range` 4.
* **241 sites** report `reads-not-all-call`: the proc is not called with a
  literal argument at all — it is passed as a `BlockArgumentNode` (`pr.call(3)
  &pr`, `map(&pr)`), i.e. the parked Proc VALUE model.
* Per-program, the 32 sole-obstacle programs split 17 `noncall-read` (`&pr`),
  7 `all-args-unmappable`, 7 `other` (the `curry` family), 5
  `some-args-unmappable`, 2 inline-only.

So the parameter cannot be spelled from what the emitter knows: `CR_POLY_LOCALS`
is 0 (`src/codegen_crystal.c:1563`), so a `TY_POLY` local is not emitted as
`SpValue` and `cr_map_type` deliberately answers 0 for `TY_POLY_ARRAY`
("Array(untyped)") and `TY_POLY_POLY_HASH`. A `Proc(SpValue, …)` signature would
also require every operation in the proc BODY to dispatch on the box — exactly
the parked boxed-container model. **No bounded rung; the item stays parked**
(the 9 sites that are `nil`/`io`/`range` arguments do not reach it either: each
program that mixes a mappable and an unmappable call site needs one signature
acceptable to both, so no program is a half win).

## The other big bucket, measured the same turn

The poly/unknown-IVAR refusal is 171 sole-obstacle programs / 431 refused
declarations. Kind split: `poly` 206 (reads not all nil-safe → parked),
`poly_array` 121, `poly_poly_hash` 51, `int_array_array` 21, `sym_poly_hash` 11,
`float_array_array` 5. 47 programs are refused ONLY by a poly-element container
(parked boxed-container model); only 5 are refused only by the nested-array
types, and those need the analyzer to type the element of a nested literal.
Nothing here is a bounded rung either.

## Frontier at this HEAD (fresh WHYS survey, 9,159 programs, 31 s, 16 jobs)

2,363 emitted / 6,796 refused / 2,152 programs whose emitted output is empty,
of which 2,152 have exactly one first-obstacle line. Largest buckets:
immutable-`String` mutation 129, `Array#pack` 40, `IO#external_encoding` 36,
`Struct` constant 24, `String#b` 9, `method 'min'` 9, the exception-catch
spellings 9 + 8 + 8, `Thread`/`Fiber`/`Queue` 32. The only coherent small family among the
non-parked buckets was `Range#overlap?` (4 sole programs), and that is what this
turn landed (see the phase-n80 entry in `docs/internals/crystal-backend.md`):
`cr_range_overlap` gives Ruby's answer for a definite-Range receiver with a
definite-Range argument (Ruby's own rule, read off `range.c:range_overlapping_p`
and confirmed by a CRuby probe — `true` for both empty, `false` for an empty
beginless end, `false` for a string range whose bounds are not `String#<=>`
comparable, `TypeError: wrong argument type Integer (expected Range)` for a
non-Range argument, all three bounds evaluated before the check). It turns
`test_range_overlap_array_flatten_depth` BUILDFAIL→PASS; the other three programs
move to their next seam (`test_int_float_exact_compare` also needs a
`(2.5..7.0).include?(3.5)` arm and the parked class-value `is_a?(Float)`, the two
others a boxed receiver and `bsearch`'s TypeErrors), so the turn is +1 PASS with
no new DIFF and no exposure — the census first measured `test_range_bsearch` as
an exposure and that arm was narrowed away before landing.

## Conclusion

The `polyparam` bucket is cause (a): boxed `.call` arguments (and, for 241 of
352 sites, no call site at all — `&pr`). It needs the parked boxed-value model,
not a per-call-site spelling. Recorded here so the next turn does not re-open
it; `STATE.md`'s `## NEXT` now names the boxed-container model's two entry
points (`SpValue`-typed poly slots, and the `Proc(SpValue)` signature + body
dispatch) instead of this item.
