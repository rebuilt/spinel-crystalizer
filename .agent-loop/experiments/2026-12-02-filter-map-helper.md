# 2026-12-02 — `Enumerable#filter_map` helper (iteration 18 of the 2026-12-02 run)

## Hypothesis

The whole-corpus sole-obstacle census names FIVE programs whose only refusal is
a synthesized `__enum_filter_map__0` call. Ruby's `filter_map` drops nil AND
false; Crystal has no `filter_map` and its `compact_map` drops only nil, so a
gated helper emitted behind a `uses_filter_map` flag should clear them:

```
def sp_filter_map(a : Array(T), &block : T -> U) forall T, U
  r = [] of U
  a.each { |x| v = yield x; r << v unless v.nil? || (v.is_a?(Bool) && v == false) }
  r
end
```

Probed in `/tmp/exp/fm/t.cr`: an `Array(Int64?)` (`[1, nil, 2]`), an
`Array(Int64 | Bool | String)`, and a plain `Int64` array all matched CRuby
(`[1, 2]`, `[1, "x"]`, `[3]`). `v.is_a?(Bool) && v == false` compiles even when
`U` has no Bool member. A second overload for the boxed `Array(SpValue)` carrier
(where Ruby's nil is an `SpValue` WRAPPER, so `v.nil?` is false and the raw has
to be tested) was also probed; overload resolution prefers the specific
`Array(SpValue)` arm.

## Commands and result

Emitting the five candidates (the gate first claimed `ty_is_array ||
ty_is_obj_array`):

| program | receiver kind | emitted | result |
|---|---|---|---|
| `and_short_circuit_nil` | `TY_POLY_ARRAY` literal | yes | **PASS** (byte-identical) |
| `chunk_source_block_binding` | `TY_POLY_ARRAY` chained | yes | builds, CRASHES at a later unrelated seam (`runs.map(&:sum)` over a stored `chunk_while` iterator — `sp_sum_any` on an element) |
| `index_store_unsettled_local` | `TY_INT_ARRAY` local | yes | builds, CRASHES at an earlier unrelated seam (`a[3] = 1`: Ruby's append-at-size/pad, Crystal's `Array#[]=` IndexError) |
| `nil_sentinel_from_index_compact` | `TY_INT_ARRAY` literal | yes | builds, CRASHES at a later unrelated seam (`"x"[5, 1]`: Ruby nil, Crystal's `String#[]` IndexError; a hand-patched `s = nil` made the WHOLE program byte-identical to CRuby) |
| `with_index_poly_recv_nil_elem` | `TY_POLY` | no | still REFUSED |

The emitted filter_map calls themselves are correct in every one of the four
(the expected lines printed before each later crash).

## Narrowing

Per the item's rule ("narrow the receiver kind rather than ship the exposure"),
the arm now claims only a **POLY-element array LITERAL** receiver
(`nt_kind(argv[0]) == NK_ArrayNode && comp_ntype(...) == TY_POLY_ARRAY`), the one
shape measured byte-identical end to end. Everything else keeps the named
refusal, so the corpus has 0 regressions, 0 new DIFF and 0 REFUSED→BUILDFAIL
exposures. Manifest delta is exactly ONE program (`test_and_short_circuit_nil`,
REFUSED→PASS; 2,651 emitted). A targeted run of it reports PASS.

Parked behind the narrow gate (each an independent rung, in size order):

1. `index_store_unsettled_local` — an `Array#[]=` at index == size is Ruby's
   append, and past it Ruby pads nils (the nil-EXTENSION representation rung).
2. `nil_sentinel_from_index_compact` — a String `[start, len]` read past the end
   is nil; the value flows through a local whose reads are not nil-tolerant, so
   the read is emitted with `[]` not `[]?`. A static inline-literal fold (a
   literal receiver with a literal out-of-range start) would need the
   filter_map gate widened to a concrete-element literal as well.
3. `chunk_source_block_binding` — a STORED blockless `chunk_while` iterator then
   `.map(&:sum)`: the emitted `sp_sum_any(element)` call mis-types the chunk,
   and the same program also needs the auto-splat nil fill at
   `map { |x, y| }` over a one-element chunk.
4. `with_index_poly_recv_nil_elem` — receiver is `TY_POLY`; needs a run-time
   Array arm plus its later seams.

## Per-name frontier (measured the same turn)

A whys scan of all 6,674 non-PASS programs, keeping the un-normalized
sole-obstacle reasons, gives the per-method-name counts behind the 466-program
`method 'X' is not in the Crystal subset` bucket:

```
42 proc      26 Complex   24 class        20 method    18 ffi_func
10 define_method   9 lambda   9 b (block param name)   5 hash
```

`proc` + `lambda` = 51 programs, the largest coherent family; the lambda/`->`
literal arm already exists (2026-11-18 rung, +12 PASS), so a bare `proc { }` /
`Kernel#proc` arm through the same emitted closure is the obvious next rung.
