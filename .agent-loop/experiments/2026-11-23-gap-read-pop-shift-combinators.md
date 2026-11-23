# 2026-11-23 — phase n50: the gap model reaches an array whose reads include `pop`/`shift`/the combinators

Item 1 of the iteration-17 handoff: the nil-extension WRITE / ELEMENT model. The
handoff named ten members; per-program measurement (below) says nine of them are
not this rung, so the note records what the item actually is before any code.

## What the named members actually are

`bin/spinel --target crystal <prog> -S` with `SPINEL_CRYSTAL_WHYS=1`, plus the
adopted run's own status:

| member | status at HEAD | real blocker |
|---|---|---|
| `array_nil_bit_after_shift_and_backtrack` | DIFF (`Index out of bounds`) | **this rung** — gap store not taken |
| `loop_bounded_index_read` | DIFF | `gs += g[k]` on a widened `g` needs the element assert (a concrete-op use) |
| `nested_while_shared_header` | DIFF | the growth store is on a PARAMETER (`grow(a, n)`, `holes(a)`) — iteration 607's caller-widening wall |
| `ptr_array_nil_elem_{alias,call,read_*,store_*}` (9) | REFUSED | `the exception class 'NoMethodError' has no Crystal equivalent to catch` — the parked rescue-catch rung, NOT the element model (only `_call` also lists the gap-store obstacle) |

The handoff's other names (`boxed_array_literal_ptr_nil_store`,
`dynamic_ptr_array_nil_elem_read`, `nil_element_array_min_max`, …) are **not test
names in this repo** — no such file exists under `test/`. What exists is the nine
`test/ptr_array_nil_elem_*` programs, and all nine are refused on the rescue
clause, which is on the handoff's own do-not-touch list.

## Discriminating probes (no source change)

**The out-of-range read is already landed.** Four probes (`a = [1,2,3]; r =
ARGV.size`): `p a[r+5]`, `v = a[r+5]; p v`, `if a[r+5].nil?` all agree with CRuby
today — the emitter already spells a nil-tolerant dynamic index read `[]?`. Only
the METHOD-TAIL read (`def f; a[r+5]; end; p f`) still raises. So the read half is
not the gap; iteration 592's "regresses four PASSes" only applies to the
non-nil-tolerant use.

**The `hash_nil_key_*` family still cannot take `sp_hash_key_p` alone.** p5/p6
reproduce it: `ints = [5,6]; b = ints[ARGV.size+7]; seen[b] = 1` binds `b` from a
read that answers Ruby's nil, but the *binding* is a write, not a nil-tolerant
use, so it emits `b = ints[… + 7]` (no `?`) and the program dies before `key?`
runs. That is iteration 47's measured 1 PASS / 8 DIFF, unchanged by this work:
the `SpClassName`/`sp_hash_key_p` patch stays parked until a local bound from a
may-nil index read is declared nilable (iteration 648's `cr_local_write_may_nil`
is the natural hook) **and** the boxed carrier's `[]=` boxes the value.

**`hoisted_store_clears_nil_bit` is also the parameter wall.** `x = [1,2,3]; x[1]
= [5][ARGV.size+3]` needs `x : Array(Int64?)`, and the program then calls
`fill(a : Array(Int64))` with it — the emitter spells that annotation from the
analyzer's Ruby type, so widening `x` is a BUILDFAIL, exactly `nested_while_shared_header`'s
blocker. Not this rung either.

## The discriminating hand-patch (what the rung IS)

`array_nil_bit_after_shift_and_backtrack` builds from `[1.5]` / `[5]` and stores
`a[2+n] = 2.5` / `b[2+n] = 7`: Ruby grows the array and pads the hole with nil,
Crystal raises. `cr_scan_gap_arrays` (iteration 528, alias-extended by 887)
already models this — a computed TY_INT index past a literal's length counts as a
hole (`gap = 1`) — but its companion `cr_gap_read_ok` refused the widening because
the array's other reads include `a.pop`, `a.shift`, `p a.shift` and
`b.combination(1)`. Hand-patching exactly what that scan would then emit

```
a = [1.5] of Float64?                 b = [5_i64] of Int64?
sp_arr_gap_store(a, 2_i64 + n, 2.5)   sp_arr_gap_store(b, 2_i64 + n, 7_i64)
```

built and printed **byte-identical to CRuby** — for `ARGV` empty and for `ARGV =
["1"]` (the two gap lengths). So the gap model's WRITE half is complete and
correct; only the read gate was too narrow.

## The change

`cr_gap_read_ok`'s receiver-call arm, in the style of the list it already keeps:

- `pop`, `shift` join the **value-reading** set (`[]`, `at`, `first`, `last`,
  `fetch`, `min`, `max`): they answer AN ELEMENT, so their own value must be
  consumed nil-tolerantly (`a.pop` as a statement — discarded; `p a.shift` —
  printed). Not accepted unconditionally.
- `combination`, `permutation`, `repeated_combination`, `repeated_permutation`
  join the **non-value** set (like `map`, `sort`, `each`): they answer an
  Enumerator of ARRAYS of elements, never a bare element.

## Measured outcome

- `crystal_emission_manifest.sh check` before `generate`: **exactly 1 CHANGED,
  0 NEW-EMIT, 0 NOW-REFUSED** (`test_array_nil_bit_after_shift_and_backtrack`).
- That program through the corpus harness: **DIFF → PASS**, byte-identical.
- The six corpus programs whose emit log mentions the gap-store refusal
  (`array_delete_block_float_past_int`, `chunk_family_nil_elem`,
  `cmp_two_elem_reads`, `each_cons_slice_chain_nil_elem`,
  `int_elem_operand_order`, `ptr_array_nil_elem_call`) all still REFUSED — their
  remaining reads genuinely cannot carry a nil, so the widening stays refused
  where it should.
- Full gate green: `agree=131 refuse=17 diverge=0`, inventory clean at 30 rows.

HEAD therefore reads **PASS 2,204 / DIFF 29 / EXITDIFF 2 / BUILDFAIL 94 / REFUSED
6,830**, and the `test_array_nil_bit_after_shift_and_backtrack` inventory row
(nil-extension, structural) is **stale** — it must be dropped at the next
adoption, which is the first run whose results record that program as PASS.

## What the rung still needs, sized

1. **The parameter wall** (`nested_while_shared_header`, `hoisted_store_clears_nil_bit`):
   a callee's `Array(T)` annotation must widen when every call site passes a
   nil-extension array. Both `cr_scan_gap_*` scans are scope-keyed and skip
   parameters entirely. Emitted evidence at HEAD (`bin/spinel --target crystal
   <prog> -S`, post-n50):

   ```
   hoisted_store_clears_nil_bit: def fill(a : Array(Int64))
                               : x = [1_i64, 2_i64, 3_i64]
                                 x[1_i64] = [5_i64][ARGV.size() + 3_i64]
   nested_while_shared_header:   def holes(a : Array(Int64))
                               : a[(i + k) + 4_i64] = [7_i64][i + 5_i64]
   ```

   i.e. the value read carries no `?` (Ruby answers nil, Crystal raises
   IndexError) and the callee annotation is concrete. The may-nil VALUE case is
   NOT gap evidence today — `cr_scan_gap_arrays` only fires on a computed index
   past a literal's length. Cheapest experiment: hand-widen ONE annotation plus
   its call site (`def holes(a : Array(Int64?))` with `holes([1, 2, 3] of
   Int64?)`, and the `?` on the value read) and see whether the body compiles and
   answers CRuby, with and without ARGV; then find who else calls it.
2. **A concrete-op element use** (`loop_bounded_index_read`): `gs += g[k]` needs
   either an element assert that raises Ruby's `TypeError`/`NoMethodError` for nil
   (Ruby: `1 + nil` is `TypeError: nil can't be coerced into Integer`) or a
   flow proof that the loop fills the hole before reading it.
3. **A may-nil binding** (`hash_nil_key_*`, and the parked `sp_hash_key_p`
   patch): the local's declaration, not its use, must take `[]?`.
