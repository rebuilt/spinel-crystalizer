# 2026-12-06 (n300) — `test_index_opw_local_recv_root` is three rungs, not one

Item as handed: a `String`-typed user parameter handed an SpStr value
(`hist("\x01\x02\x03".b * 4, …)`) must be spelled `String | SpStr`, so the
program typechecks. That half is real and was built — and it turned out to be
the *second* of three rungs, because the program then BUILDS AND ANSWERS
WRONGLY. This note records all three, with the measurements.

## 1. The parameter marking (built, then REVERTED — it buys a DIFF, not a PASS)

The diagnosis in n297's note was right: the emitted header is
`def hist(rows : String, …)` against the argument
`sp_str_mul(SpStr.new(("\x01\x02\x03").to_s), 4_i64)`.

Two arms were missing, and both were needed (probes in this dir's shape):

| call | `cr_value_is_spstr` (emission) | `cr_scan_is_spstr_d` (parameter marking) |
|---|---|---|
| `"…".b` | `cr_str_b_spstr` (n297) | **absent** |
| `s * n`  | **absent** | **absent** |

So even `hist("…".b, 12)` — no `*` at all — left the parameter `String`: the
`b` arm exists only on the emission side. Added `cr_str_b_spstr` and
`cr_str_mul_is_spstr_scan` to the scan's CallNode chain (beside the existing
`+` arm) and a `*` arm to `cr_value_is_spstr`, all sharing ONE shape gate
`cr_str_mul_shape_ok` so the emission arm (which produces `sp_str_mul`) and the
model can never disagree about which `*` is the helper. The gate also requires
`comp_ntype(receiver)` ∈ {`TY_STRING`, `TY_STRBUF`} and the argument
`TY_INT`/`TY_BIGINT`, the house convention of the `b`/`+@` arms.

Verified with three probes: `def hist(rows : String | SpStr, …)` is emitted for
`hist(x.b, …)`, `hist(x * 3, …)` and `hist((x + y) * 2, …)`.

**Crash found and bounded.** The unbounded `cr_value_is_spstr(receiver)` the `*`
arm asks SEGFAULTS the compiler on `D = Data.define(:a, :b); d.with(b: d.b * 2)`
(rc 139): the Data/Struct member read asks `cr_ivar_is_spstr`, whose member
write-value walk asks the `*`, which asks the member — `cr_value_is_spstr` ↔
`cr_ivar_is_spstr` with no bound (n654 bounded only the pre-pass, whose arms
pass `depth + 1`; the value model has no depth argument). Fixed by an ambient
frame count on `CrGen` (`mul_spstr_depth`, ≥4 answers "not a mutable String"),
which is what the *scan* already achieves with its depth parameter.

**Why it was reverted.** With the marking + rung 3 landed, the program builds
and runs:

```
CRuby            [10, 20, 30, 1000]   [1000, 499500.0]   [1000, 999000]   3890
Crystal (ours)   [10, 25, 30, 1000]   [1000, 499500.0]   [1000, 999007]   3891
```

i.e. **BUILDFAIL→DIFF** — the trade the contract forbids ("honest refusal is
progress; a hidden divergence is not"). The rung is parked, whole, as
`.agent-loop/experiments/2026-12-06-index-opw-param-marking.patch` — apply only
its `cr_str_mul_shape_ok` / `cr_str_b_spstr`-in-the-scan /
`cr_value_is_spstr`-`*`-arm / `mul_spstr_depth` hunks (the `cn_spx_size_name` +
`in_spx_size` hunk of that same patch LANDED as n300, so a plain `git apply`
now conflicts). It must land WITH rung 2 below, never alone.

## 2. The real blocker: `recv[key] op= v` does not snapshot the receiver

Ruby evaluates the receiver's *value*, then the key, then the right-hand side,
and applies the read-modify-write to the receiver value it already captured. The
emitter reads the local again after the key, so a key (or RHS) that REBINDS the
local writes into the NEW array:

```ruby
a = ints3                                        # [1, 2, 3]
a[(a = [10, 20, 30] + […].size; 1)] += 5         # Ruby writes into [1,2,3]
a                                                # => [10, 20, 30, 1000]
```

Ours answers `[10, 25, 30, 1000]` (the `+5` landed at index 1 of the *new*
array); the same shape through the RHS (`rebind_rhs`: 999000 vs 999007) and
through an ivar (`@h[swap] += 1`: 3890 vs 3891). Fix shape: bind the receiver and
the key into temps **before** the right-hand side (`__r = a; __k = k;
__r[__k] = __r[__k] + v`), value position answering `__r[__k]`. That is the
Crystal mirror of what this test documents for the C backend's rooting.

## 3. LANDED: `map(&:size)` answers an Int64

`size`/`length`/`count`/`bytesize` are Int32 in Crystal and Integers in Ruby, and
inside the parser's `&:sym` desugar (`{ |_spx| _spx.size }`) that answer IS the
block's value — so Crystal infers `Array(Int32)` for the map where every other
integer in the program is Int64, and `@h = [0, 0, 0]` rejects
`@h = xs.map(&:size)` with "must be Array(Int64), not Array(Int32)". The
analyzer types the call `TY_INT` already; this is n274/n742's write-side
widening taken at the value itself, at the top of `cr_emit_expr_raw`, gated to
the desugar's own `_spx` parameter and guarded by `in_spx_size` so the wrapper
cannot wrap itself.

Measurement: manifest delta **exactly 8 programs** (of 36 that mention
`(&:size)`/`(&:length)`/`(&:count)`/`(&:bytesize)`; the rest are refused for
other reasons), all 8 run through the corpus harness: **7 PASS / 1 BUILDFAIL** —
the seven baselined PASSes held, `test_index_opw_local_recv_root` holds its
BUILDFAIL at rung 2. **0 PASS gained, 0 lost, 0 new DIFF**; gate green
(agree 178 / refuse 18 / diverge 0, inventory clean at 38 rows). Int32 and Int64
print identically, so the step is output-neutral everywhere it changed; what it
removes is a whole class of type disagreement (and, at > 2^31, a wrong answer).
