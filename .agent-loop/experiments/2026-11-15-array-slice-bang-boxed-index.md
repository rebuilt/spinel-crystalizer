# Array#slice! with a boxed or parenthesised index (iteration 18)

## The question

`Array#slice!` is only translated for `(start, len)` and for a *literal* Range
node (`nt_kind(argv[0]) == NK_RangeNode`), so every other single-index form is
named-refused: `a.slice!(pick(n))` (a boxed Float | Range | Integer),
`strs.slice!((churn; 5))` (a parenthesised Integer on a call receiver),
`ints.slice!((churn; 5..7))` (a parenthesised Range), `c.slice!(x)` (a boxed
Range | Integer). Four corpus programs, one obstacle each. Can ONE run-time
helper answer all of them, given that Ruby's single-index form answers the
ELEMENT while the Range form answers an ARRAY — i.e. the answer type depends on
the *runtime* kind of the argument?

## CRuby's answer, measured (not guessed)

`test/slice_bang_boxed_index_range.rb.expected` is CRuby 4.0.9's own output:

| call | answer | receiver after |
|---|---|---|
| `[1,2,3,4].slice!(1.5)` | `2` | `[1, 3, 4]` |
| `.slice!((1..))` | `[2, 3, 4]` | `[1]` |
| `.slice!((1..2))` | `[2, 3]` | `[1, 4]` |
| `.slice!((1...3))` | `[2, 3]` | `[1, 4]` |
| `.slice!((..-2))` | `[1, 2, 3]` | `[4]` |
| `.slice!((7..9))` | `nil` | unchanged |
| `.slice!(-1)` | `4` | `[1, 2, 3]` |
| `.slice!(99)` / `.slice!(-99)` | `nil` | unchanged |

So the scalar argument goes through `to_int` (a Float truncates), the Range ends
go through `to_int` too, and the answer type differs per argument kind.

## The discriminating probe

`/tmp/nix-shell.arlqqm/opencode/exp/slice1b/probe.cr`: the shipped
`sp_slice_bang_r` text, plus

```crystal
def sp_slice_bang_1(a : Array(T), idx) : (Array(T) | T | Nil) forall T
  if idx.is_a?(Range)
    sp_slice_bang_r(a, idx)
  else
    i = idx.is_a?(Int) ? idx.to_i64 : sp_slice_bang_int(idx)
    j = i < 0 ? a.size + i : i
    return nil if j < 0 || j >= a.size
    a.delete_at(j)
  end
end
```

driven over the whole `slice_bang_boxed_index_range` matrix.

Results:
- `idx.is_a?(Range)` DOES narrow a union of
  `Range(Int64, Int64) | Range(Int64, Nil) | Range(Nil, Int64) | Float64 | Int64`
  (the type `pick` is emitted with — confirmed by emitting `p a[pick(n)]`), and
  Crystal accepts a `Range(Int64, Int64 | Nil)` value at the shipped
  `r : Range` annotation.
- Every row matched CRuby byte-for-byte (compare against the program's own
  `.expected`; the only differing rows of the probe were the `slice`/`[]` line I
  substituted, which Crystal's Array has no `slice` for and which the emitter
  already translates through the index path).
- A union answer `Array(T) | T | Nil` PRINTS correctly (`p [n, …, a]` gives
  `[0, 2, [1, 3, 4]]`, and for a mixed literal `[1, "b", :c, 4.0]` it gives
  `[0, "b", [1, :c, 4.0]]`).
- A duplicate `class TypeError < Exception` in one Crystal file COMPILES (it is
  a legal reopen), which is why the emitter's many TypeError raisers each emit
  the declaration without excluding each other; the new raiser follows that
  convention with the `comp_class_index(c, "TypeError") < 0` guard the
  `rb_exc_type` block uses.

## The decision

Three statically-decided spellings, one run-time split only when the kind is
genuinely undecided, so an answer that is used in a definite position keeps the
narrowest type:

- `a0` is a Range (`NK_RangeNode`, `TY_RANGE`, `TY_FLOAT_RANGE`) -> the shipped
  `sp_slice_bang_r` (this is what the parenthesised-Range sites need).
- `a0` is `TY_INT`/`TY_BIGINT` -> a new scalar helper `sp_slice_bang_idx`
  answering `T?` (what `strs.slice!((churn; 5))` needs).
- otherwise (POLY/UNKNOWN) -> `sp_slice_bang_1` with the run-time split.

`sp_slice_bang_int` reproduces Ruby's `to_int` protocol (and its two
TypeErrors), because a bare `idx.to_i64` would silently answer `0` for a String
where Ruby raises (`String#to_i64` exists) — the same reason `sp_to_int_arg`
exists. It is a separate name so the dig block's copy is untouched: sharing it
would re-emit every dig program.

All of it sits behind ONE new flag so the unconditional prelude is untouched.
The arm is gated to an ARRAY receiver (`ty_is_array` / `TY_POLY_ARRAY`) and the
String arm keeps its precedence (it is earlier in the emitter); every `slice!`
shape still unclaimed keeps the named refusal.

## Result (same turn, after the run)

Manifest delta EXACTLY 6 programs (2,128 -> 2,132 emitted, 7,031 -> 7,027 refused):
four `REFUSED` -> hash lines (`test_cycle_slice_delete_at_join_recv_hold`,
`test_slice_bang_boxed_index_range`, `test_float_range_index_boxed`,
`test_shift_slice_values_at_recv_root`) and two re-hashes
(`test_poly_index_range_forms`, `test_poly_index_range_read_local`, which gained the
`sp_arr_at_1` helper block). All six re-run through `scripts/crystal_corpus.sh`:

| program | before | after |
|---|---|---|
| `test_cycle_slice_delete_at_join_recv_hold` | REFUSED | **PASS** (byte-identical) |
| `test_slice_bang_boxed_index_range` | REFUSED | **PASS** (byte-identical) |
| `test_poly_index_range_forms` | PASS | PASS (held) |
| `test_poly_index_range_read_local` | PASS | PASS (held) |
| `test_float_range_index_boxed` | REFUSED (baseline: BUILDFAIL) | BUILDFAIL |
| `test_shift_slice_values_at_recv_root` | REFUSED | BUILDFAIL |

`test_shift_slice_values_at_recv_root` is the honesty debt of lifting a refusal:
its next seam is `sp_hash_values_at(h : Hash(K, V), ks : Array(K))` over the boxed
`Hash(SpValue, SpValue)` with an `Array(String)` key array. Measured: boxing the
keys at the CALL SITE fixes `values_at` and moves the error to the miss arm,
`e.sp_key = k` ("expected argument #1 to 'KeyError#sp_key=' to be (Bool | Float64 |
Int64 | String | Symbol | Nil), not SpValue"). The route left is an overload for the
boxed hash that boxes per key and fills `sp_key` through `sp_hash_key_field`; named
in `BLOCKERS.md`. `test_float_range_index_boxed` needs the Float `String#[]` reads
and the boxed Range splice (the parked emitted-union member / boxed-container model)
and cannot PASS from this rung.

Dead ends measured and NOT shipped:
1. `sp_slice1_boxed` using the shipped `sp_to_int_arg` — shares its flag, so every
   `dig` program would re-emit. Replaced by `sp_slice_bang_int` under
   `uses_arr_slice_idx`.
2. Extending `sp_slice_bang_r`'s return to the union so one helper answers both
   forms — `v = a.slice!(99)` then prints `nil` where the program's `.expected` is
   the element, and it re-hashes every shipped Range `slice!` program.
3. A named REFUSAL for `String#[]` with an undecided index — regressed five
   baselined PASSes (`test_poly_index_range_forms`, `test_range_held_{begin,case,
   elsif_ladder,rescue_mod}`), and `CR_DBG_IX` showed identical kinds (recv=6 STRING,
   idx=50 POLY, call=6 STRING) at a site that compiles natively and one that does
   not. The emitter cannot tell a `String | SpStr` union from a `String | Int64`
   one: the parked emitted-union member list, so the refusal was removed.
4. Keeping `.not_nil!` on every `slice!` form — `test_array_slice_bang`
   PASS->BUILDFAIL, because `v = a.slice!(99)` is a `.not_nil!` on nil.
5. An ungated `[]`/`slice` arm — `test_issue_2944` and the two
   `ivar_recv_before_boxed_index_*` PASSes went BUILDFAIL (a nested store
   `g[r][c] = v` assigns through the value the desugar holds), hence
   `cr_index_read_stored_through` plus the literal-receiver gate.
