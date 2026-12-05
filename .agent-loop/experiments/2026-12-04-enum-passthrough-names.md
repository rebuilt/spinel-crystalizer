# The remaining `__enum_*` passthrough names: filter_map, flat_map, partition, tally

## Hypothesis

`cr_enum_passthrough` already maps `partition` (Array/Range) and `tally` (Array)
and has a separate `filter_map` arm gated to a `TY_POLY_ARRAY` literal. The
HANDOFF reports ~37 sole-obstacle programs still refused at the synthesized
`__enum_filter_map__N` / `__enum_flat_map__N` / `__enum_partition__N` /
`__enum_tally__N` helpers. Widening the safe shapes should turn some of them
into PASSes without changing any baselined PASS.

## Measurement of the CURRENT binary (the run logs are stale)

The delta run `20261204-150030` reuses the verdict (and the `.emit` log) of a
program whose emitted `.cr` and source are unchanged, so a refusal reason may
name a seam the current emitter already handles. Recomputing the sole-obstacle
histogram with `bin/spinel` at HEAD over the 174 programs whose first run-log
obstacle mentioned `__enum_` gives, per method name (a program counts when
EVERY `spinel-crystal-why` line is `a compiler-synthesized helper call` and all
of them name one method):

```
13 flat_map
 9 filter_map
 1 partition
 0 tally
```
`test/send_literal_enumerable_builtin` is NOT a tally target any more: its
`send(:tally)` lines emit, and its only remaining obstacle is `__enum_max_by__0`.
`test/hash_enumerable_eql_batch` still stops at `__enum_tally__0` (a Hash
receiver), and Ruby prints its pair-Array keys where Crystal prints pair
Tuples.

## Crystal probes (`/tmp/exp/enum_passthrough`)

CRuby 4.0.9 vs Crystal 1.19.1, byte-identical after the runtime's Hash/Symbol
`inspect` reopen:

```
p [1, 2, 3].flat_map { |x| [x, x * 10] }          # [1, 10, 2, 20, 3, 30]
p (1..3).flat_map { |x| [x] }                      # [1, 2, 3]
p [1, 2].flat_map { |x| [x.to_s] + ["z"] }         # ["1", "z", "2", "z"]
h.partition { |k, v| v.even? }.to_a -> parts; parts[0].to_h
                                                   # {:b => 2, :d => 4}
p [1, 2, 3].flat_map { |x| next [0] if x == 2; [x, x] }
                                                   # [1, 1, 0, 3, 3]
p [1, 2, 3, 4].flat_map { |x| x.even? ? [x] : [] }  # [2, 4] (typed `[] of T`)
```

Crystal's native `flat_map` is exactly Ruby's for a block whose answer is an
Array, but it rejects a scalar answer, so the claim must be static.

`sp_filter_map`'s generic arm returned `Array(U)` where `U` included Nil
(`[] of U`), so `...[].filter_map { |x| x if x.even? }.sum` did NOT compile.
Crystal's own `compact_map` strips Nil by typing the accumulator
`typeof((yield Enumerable.element_type(a)).not_nil!)`; that spelling compiles
for a conditional/nil tail, a Bool tail (`false` still dropped at runtime), a
valueless `next`, and `.sum` over the result:

```
p sp_filter_map([1,2,3,4,5,6]) { |x| x * 2 if x.even? }.sum   # 24
p sp_filter_map([1,2,3]) { |x| x.even? ? x : false }          # [2]
p sp_filter_map([1,2,3,4]) { |x| next if x == 2; x > 1 ? x*10 : nil }
                                                             # [30, 40]
```

## First attempt (wider) and why it was narrowed

The first gate claimed every statically-array receiver and a Hash `partition`
with a two-required-parameter block. Over the same 175-program subset it gave
7 REFUSED→PASS but also 3 REFUSED→DIFF and 2 REFUSED→BUILDFAIL. None of the
five was caused by the claimed construct's own answer:
`test_index_store_unsettled_local` crashes at a nil-extension `a[3] = 1`,
`test_nil_sentinel_from_index_compact` at `"x"[5, 1]` (Ruby nil, Crystal
IndexError), `test_chunk_source_block_binding` at an `&:sum` over a chunk the
emitter auto-splats, `test_issue_2991` at the emitter's tuple-blind
`sp_to_h(Array)`, and the two flat_map build errors at a call-receiver seam.
Those programs were refused before, so claiming their filter_map exposed an
unrelated gap rather than fixing it. The gate is therefore narrowed to DIRECT
array/`Range` receivers (plus excluding a literal with a nil-sentinel element)
and the Hash `partition` claim is dropped; all five stay refused.

## Landed result

- `filter_map`: a direct array literal (with no nil-sentinel element) or an
  integer `Range` (via `.to_a`); the helper now strips Nil from its accumulator
  type so `.sum` over the answer compiles.
- `flat_map`: a direct array literal or a statically-known `Range`, and only
  when the block's TAIL is a concrete Array and every `next VALUE` is one too.
- `partition`: a monomorphic OBJECT array joins Array/Range in the table.
- `tally`: unchanged (the Array case already emits; the one remaining Hash
  receiver would print pair Tuples where Ruby prints pair Arrays).

Subset measurement (175 programs that mention one of the four names, jobs 8):
**8 REFUSED→PASS, 0 PASS regressions, 0 new DIFF, 0 new BUILDFAIL**:
`filter_map`, `filter_map_next_guard_conditional_tail`,
`nested_array_inspect`, `range_comparable_wave8`, `next_value_flat_map`,
`range_flat_map`, `empty_block_param_shadow`, `poly_reduce_operator_symbol`.
The emission-manifest delta is exactly those eight programs plus
`and_short_circuit_nil` (a baselined PASS whose `sp_filter_map` helper text
changed; it re-ran PASS). Gate green (agree=177).
