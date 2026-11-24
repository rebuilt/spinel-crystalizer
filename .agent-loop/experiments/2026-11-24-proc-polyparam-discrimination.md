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
The only coherent small family among the
non-parked buckets was `Range#overlap?` (4 sole programs). It was built and
measured during this turn but it is NOT in the committed tree: the working tree
was reset to the committed emitter snapshot part-way through (see the
environment note below), which discarded the uncommitted emitter change together
with the earlier iteration's uncommitted files, and this snapshot's emitter API
differs enough that the validated patch does not compile here. `Range//overlap?`
therefore stays a NAMED REFUSAL at this HEAD and no PASS count moves.

What was measured, and what the next turn needs to re-derive it (also named in
`STATE.md`'s `## NEXT`): Ruby's rule, read off `range.c:range_overlapping_p` and
confirmed by a CRuby probe -- `true` for two empty ranges, `false` for an empty
range against a non-empty one, `false` for a string range whose bounds are not
`String#<=>` comparable (`(1..5).overlap?("a".."c")`), `TypeError: wrong argument
type Integer (expected Range)` for a non-Range argument, all three bounds
evaluated before any compare, and the `first == last` case gated on either side
excluding its endpoint. Measured against that tree: manifest delta exactly the 4
overlap programs, `test_range_overlap_array_flatten_depth` byte-identical to
CRuby, the other three moving to their next seam (`test_int_float_exact_compare`
also needs `(2.5..7.0).include?(3.5)` and the parked class-value `is_a?(Float)`;
`test_range_overlap_empty_boxed` and `test_string_range_overlap_bsearch` a boxed
receiver and `bsearch`'s TypeErrors), no new DIFF; `test_range_bsearch` appeared
as an exposure in the first draft and the arm was narrowed until it did not.
This snapshot's API: `nt_int(nt, n, key, dflt)` takes four arguments, the mutable
String kind is `TY_STRBUF` (no `Sp_Str_Lit`/`Sp_Strbuf`), and there is no
`cr_lit_bool`, `cr_lit_int_exact`, `cr_node_is_str_kind`, `cr_call_involves_recv`
or `sp_cmp_any` -- the compare operands must be spelled through `cr_map_type` and
literals, or with a runtime comparator landed first.

## Environment note

`src/codegen_crystal.c`, `test/proc_inline_call_literal.rb` and
`test/proc_inline_call_hash_binding.rb` were present-but-uncommitted in the tree
this turn started from (the previous iteration's work); mid-turn the tree
presented the committed snapshot instead, and a `git checkout --` of the emitter
- which then legitimately meant "drop my census traces" - discarded that work
with them. Recorded so no future turn trusts an uncommitted tree state: verify
what HEAD actually contains before crediting or reverting anything.

## Conclusion

The `polyparam` bucket is cause (a): boxed `.call` arguments (and, for 241 of
352 sites, no call site at all — `&pr`). It needs the parked boxed-value model,
not a per-call-site spelling. Recorded here so the next turn does not re-open
it; `STATE.md`'s `## NEXT` now names the boxed-container model's two entry
points (`SpValue`-typed poly slots, and the `Proc(SpValue)` signature + body
dispatch) instead of this item.
