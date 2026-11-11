# Iteration 900 — a Float-ended Range as an Array/String index (PARKED)

Item: `test_float_range_index_boxed` (baseline BUILDFAIL).
First build error: `expected argument #1 to 'Array(Int64)#[]?' to be Int, not
(Float64 | Int32)`.

## Measurement

Emitted `.cr` reviewed line by line (debug print of every `[]`/`[]=`/`slice!`
site's receiver and argument type). The program's 14 reads split into:

| line | shape | emitted |
|------|-------|---------|
| `b[x]`, `b.slice(x)` | `Array(Int64)`, index `Int64 \| Range(Float64,Int64)` (poly) | `b[x]?` |
| `["a",1,:c][x]` | poly array literal, poly index | `[...][x]?` |
| `"abcd"[x]` | String, poly index | `sp_str_at_exact` (Range arm `s[i]`) |
| `c.slice!(x)` | poly array, poly index | `c.slice!(x)` |
| `c[x] = [9]` | poly array, poly index, Array RHS | `c[x] = [9_i64]` |
| `y[r]`, `y[0.5..1.5]`, `z[...]` | POLY receiver (Array/String union), FLOAT RANGE index | plain `[r]` — the poly-slice gate lists `TY_RANGE`/`TY_STR_RANGE` but not `TY_FLOAT_RANGE` |
| `pick(:abcd,1)[r]` | same poly gate | plain `[r]` |

CRuby converts each Range end with `to_int` (a Float end TRUNCATES:
`[1,2,3,4][1.5..2]` → `[2]`); Crystal's `[]?`/`slice`/`[]=` take Int ends only.

Only two programs in the whole corpus reach that build error (`grep` over the
176 BUILDFAIL rows of run `20261110-235333`):
`test_float_range_index_boxed` and `test_index_store_stmt_receiver_first`
(the latter is a different seam: `Array(String)#[]=` given `Int64 | Nil`).

## Why it is parked

The single-index reads can be answered with a run-time `is_a?(Range)` dispatch
(`sp_str_at_exact` already does exactly that) and a Range normalizer
(`sp_rng_i`, converting each end with `to_int`). What does NOT work is the
`[]=` line: `c[x] = [9]` with `x` an `Int | Range` union and `c` an
`Array(Int64)`. Ruby's Int-index store puts the ARRAY in the element slot (the
array becomes heterogeneous), so the non-Range arm needs `T = Int64 |
Array(Int64)`; a widened element union then cannot accept `Array(T)` for the
Range arm (`Array(Int64)` is not `Array(Int64 | Array(Int64))`) — this is the
emitted-union member / boxed-container model already parked for
`Hash#[]=` (iterations 714/884), not a dispatch-spelling problem.

Net measurable gain from the dispatch half alone: 0 PASS (the target still
stops at the `[]=` line), so it was not landed.

## Follow-up taken instead

`test_array_fill_offset_check` — `Array#fill` with a Symbol/Float offset; see
`2026-11-11-array-fill-offset.md`. Landed, +1 PASS.
