# Object-array receivers in the slice/enumerator block; three measured dead ends

Date: 2026-11-02 (iteration 484). Item: the immutable-String `<<` bucket (95
sole-obstacle programs), then the smaller tails measured against it.

## Frontier at HEAD (re-measured, corrected aggregation)

Re-ran the whole refused set with `SPINEL_CRYSTAL_WHYS=1` and both prefixes
(2,024-program sole-obstacle histogram, unchanged in shape since iteration 481):
class-body statement 155, poly/unknown ivar 149, immutable-String `<<` 95,
lambda/proc 78, pattern matching 70, 64-bit overflow 57, keyword-argument hash in
a positional position 47, `method` 39, `proc` 38, keyword/rest 32, `Rational` 30.

## Dead ends measured (no change landed for these)

- **immutable-String `<<` (95)**: the container-ELEMENT form already works at
  HEAD (`a = [+"x"]; a[0] << "!"` and `a = []; a << +"x"; a[0] << "!"` both build
  and match CRuby). The remaining sites are per-program source shapes: the first
  `<<` sites are plain local appends (`s << "!"`, `r << "!"`, `t << "!"`) whose
  value came from a method return, a Struct member (`s.a`) or an attribute read.
  The Struct case has TWO seams (`S.new(SpStr)` rejected against `@a : String`,
  then the read not marked SpStr) -- a value-model change, not a one-arm fix.
- **`Hash.new(default)` (24)**: the analyzer leaves every such hash poly
  (`f = Hash.new("nope"); f["k"] = "v"` is still poly), so the concrete
  `Hash(K, V).new(d)` spelling never applies, and the boxed carrier needs key AND
  value boxing at every store site (`d["x"] = 1` emitted a bare String key and
  failed). Reverted; the existing named refusal stands.
- **`class` bucket (23)**: dominated by `self.class.<cmeth>` (the parked
  class-value rung), not a narrow arm.
- **keyword-argument hash in a positional position (47)**: a long tail of
  different builtins (`warn(category:)`, `raise(cause:)`, `round(half:)`,
  `Time.new(in:)`, `sub("l" => "X")`), one mapping each.

## Landed: object arrays in the slice/enumerator block

`Array#each_entry` (and the slice/combinatorial family: `each_slice`,
`each_cons`, `slice_before`, `slice_after`, `repeated_permutation`,
`repeated_combination`, `each_index`, ...) are translated by a block guarded on
`ty_is_array(recv)`, which answers only for the SCALAR element kinds. An array of
user objects (`[H.new]`, TY_OBJ_ARRAY) is an Array too, so the guard skipped the
translation and the emitted program kept Ruby's `each_entry`, which Crystal does
not define -- a build failure measured on `test_object_array_walk_param`
(`a.each_entry { |r| r["C"] = 2 }`) and on a 60-line probe of the same shape.

The guard now accepts `ty_is_obj_array` as well. Manifest delta is exactly one
program (`test_object_array_walk_param`), which moves from an untranslated-name
build error to its NEXT seam (`hh[k] = v` with a String index on an `Array(Int64)`
-- a poly-receiver store), so the corpus status does not move this iteration.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD:
**PASS 1,427, DIFF 90 (2 fixable), BUILDFAIL 317, REFUSED 7,323** (unchanged).
