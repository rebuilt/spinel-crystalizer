# 2026-10-26 — nil holes in array stores (Array(T?) for a literal array)

- Date: 2026-10-26 (driver iteration 12 / loop 53)
- Item: `test_array_gap_is_nil` — DIFF (`crash:oob`), the first rung of the
  nil-extension gradient (`STATE.md`, `BLOCKERS.md`).
- Hypothesis: the program needs Ruby's nil-gap store (`a = ["x"]; a[3] = "y"`
  is `["x", nil, nil, "y"]`). Crystal's `Array(String)` cannot hold nil, but a
  literal array can be declared `Array(String?)` (`[...] of String?`), and a
  generic helper can grow it with nils exactly as CRuby does. If the element
  type only widens where every read tolerates nil, no other program changes.

## Probes

```
a = ["x"] of String?
sp_arr_gap_store(a, 3_i64, "y")   # len=1, j=3: a << nil; a << nil; a << "y"
p a            # ["x", nil, nil, "y"]
p a[1]?        # nil
p a.compact    # ["x", "y"]
```

Crystal prints nilable arrays Ruby-exactly (also for `Int64?` and `Float64?`),
`compact` narrows the element type, and the generic helper accepts
`Array(String | Nil)` for `T = String`. The boxed alternative (`Array(SpValue)`)
was not used: it would lose `compact`'s return type and force the poly-rendering
path, and the P21 notes measure regressions when boxing is widened too far.

## Change

- `cr_scan_gap_arrays` (pre-pass, next to `cr_scan_pin_flow`): marks a local
  `scope@name` when
  1. its only write in the scope is a non-empty array literal with a concrete
     element type (and no `SpStr` element),
  2. some `a[<literal k>] = v` has `k > literal length`, and
  3. every read of the name tolerates nil (`p`/`puts`/`print`/`inspect`; the
     receiver or partner of `[]`, `at`, `first`, `last`, `fetch`, `compact`,
     `size`, `length`, `empty?`, `to_s`, `zip`, `each`, `each_with_index`, `map`,
     `select`, `reject`, `sort`, `min`, `max`, `join`, `include?`, `nil?`,
     `dup`, `[]=`, `<<`, `push`, `concat`; a `[]`-family result only when it
     lands in a print/inspect argument or is discarded).
  Otherwise the local keeps today's spelling — a nil must never leak into a
  concrete operation.
- The first binding emits `name = [ ... ] of T?`; the store emits
  `sp_arr_gap_store(a, i, v)`; the helper is appended to the emitted program
  only when such a store exists (`g->uses_arr_gap`), so no other program's
  emission changes.

Two implementation traps found while building it:

1. `comp_parent_map` is declared in `analyze_internal.h`, which this file does
   not include; the implicit `int` return truncated the pointer and the scan
   segfaulted. Fixed by using `an_parent_map(nt)` (declared in `analyze.h`) and
   freeing it after the scan.
2. The declaration branch first emitted only `[ ... ] of T?` because it runs
   before the caller writes `name = `; it now writes the whole binding.

## Result

```
test_array_gap_is_nil  DIFF -> PASS
```

Emission manifest (vs HEAD): changed for exactly three programs —

- `test_array_gap_is_nil` (DIFF→PASS),
- `test_array_index_gap` (BUILDFAIL, unchanged),
- `test_int_array_foreign_values` (BUILDFAIL, unchanged).

Both still-BUILDFAIL programs were re-run and keep their status, so no baselined
PASS can move. Expected corpus PASS: 887 + `class_named` (iteration 50) + this
one = **889**, pending a clean full run.

## Still open

`test_zip_block_nil_elem` stores into `a = s.bytes` (a non-literal binding), so
the literal-length proof does not mark it; it needs a conversion
(`sp_nilable(a : Array(T)) : Array(T?)`) at the binding plus the same use scan.
That is the next rung. The `test_array_gap_is_nil` inventory row (`crash:oob`,
structural) must be removed when the next full-corpus baseline is adopted.
