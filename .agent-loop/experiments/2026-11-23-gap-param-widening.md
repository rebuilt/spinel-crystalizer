# 2026-11-23 — the gap model crosses the callee annotation (phase n51)

## Hypothesis

`test/hoisted_store_clears_nil_bit` keeps its array unmodelled for two reasons
that look circular: `x = [1, 2, 3]; x[1] = [5][ARGV.size + 3]` never fires
`cr_scan_gap_arrays` (the STORE index is IN range — it is the store's VALUE that
is Ruby's nil), and even when a local is widened, `def fill(a : Array(Int64))`
rejects the `Array(Int64?)` argument at the call. If (a) the may-nil store value
pins the local, (b) the value read is emitted nil-tolerantly, and (c) the
callee's annotation carries the nil arm when its body reads no element
concretely, the emitter alone reaches CRuby's answer.

## Probe 1 — hand-patched emitted `.cr`

`bin/spinel --target crystal test/hoisted_store_clears_nil_bit.rb -S`, then by
hand: `x = [1_i64, 2_i64, 3_i64] of Int64?`, `sp_arr_gap_store(x, 1_i64,
([5_i64][ARGV.size() + 3_i64]?))`, and `def fill(a : Array(Int64?))` /
`def ffill(a : Array(Float64?))` / `def bump(a : Array(Int64?))`. Builds; prints
`[1, nil, 3]` / `[0, 10, 20]` / `[0.0, 0.5]` / `[5, 6, 1]`, byte-identical to
CRuby with no ARGV and with `ARGV=["1"]`. (The unpatched program diverges.)

## Probe 2 — Crystal's Array invariance (the design question)

The widening cannot be unconditional: Crystal's `Array` is INVARIANT in its
element type. `/tmp/opencode/n51x/probe.cr`:

```crystal
def takes(a : Array(Int64?)) ; a.size ; end
arr = [1_i64, 2_i64]
takes([1_i64, 2_i64])   # COMPILES -- the literal is typed from the annotation
p takes(arr)            # Error: expected argument #1 to be Array(Int64?),
                        # not Array(Int64)
```

So an ARRAY LITERAL argument decides nothing (Crystal retypes it from the
annotation), and any other array-typed value — a variable, a call's answer —
forbids the widening. That is what `gap_params_bad` records: one pass marks the
parameter when every array argument reaching it is a gap-pinned local and the
body reads no element concretely, and marks the same key in `gap_params_bad`
when some other array value reaches it, so the definite annotation stays.

## Probe 3 — the deferred sibling, measured at HEAD

`test/nested_while_shared_header` (DIFF) emits `def grow(a : Array(Int64), n :
Int64)` with `a[a.size() + j] = a[i] + j` and `def holes(a : Array(Int64))` with
`a[(i + k) + 4_i64] = [7_i64][i + 5_i64]` and `v = a[i]; t += v.nil? ? 100 : v`.
Three separate pieces stand between it and the answer, none of them this rung:
the growth store is on the PARAMETER (both `cr_scan_gap_*` scans key on locals,
so nothing pins `a`), `v = a[i]` is a local bound from a may-nil element read
(the parked nil-through-locals model), and `grow`'s `a[i] + j` / `a[i] +
a.size()` are CONCRETE-OP element uses of an array that Ruby's answer says holds
nils (the assert-or-refusal limit). Manifest delta at n51 is zero for this
program: it is untouched, still DIFF.

## Result

Landed (a)+(b)+(c). `bash scripts/crystal_emission_manifest.sh check` before
`generate` reported exactly one CHANGED program
(`test_hoisted_store_clears_nil_bit`, `7ef3665a5b…` → `07f8fc5be5…`) — the impact
set is that program alone. `crystal_corpus.sh` over the 8 real members of the gap
family at HEAD: 7 PASS / 1 DIFF (`nested_while_shared_header`, unchanged) / 1
phantom REFUSED for `test/gap_store_before_branch.rb`, a name that does not exist
in the tree (it is not a corpus program; the harness reports a missing file as
REFUSED). Canaries `test_user_eq_on_nil_slot`, `test_or_default_never_nil`,
`test_nil_narrowing_flag_window`, `test_iter_bound_evaluated_once`,
`test_array_pad_through_sequence_receiver` all PASS. Gate green
(`agree=131 refuse=17 diverge=0`, inventory clean at 30 rows).
`test_hoisted_store_clears_nil_bit` **DIFF→PASS** (its baseline row is DIFF, so
the `analysis-hoisting` inventory row retires at the next adoption).

## Conclusion

The rung is three small pieces, not a model change: a may-nil STORE VALUE is
Ruby's nil-gap WRITE evidence (`cr_local_store_may_nil`), a widened array's
store VALUE is emitted nil-tolerantly (`cr_array_index_may_miss` → `nil_ok`), and
the callee annotation follows the caller only where the callee's own body reads
nothing concrete and no other call site hands it a plain `Array(T)`
(`cr_scan_gap_params` + `cr_param_is_gap_array`). The apparent circularity —
`cr_scan_gap_arrays` needs to know the callee tolerates the nil array to pin the
local, and `cr_scan_gap_params` needs the pin to mark the parameter — is broken
by asking the callee question directly (`cr_callee_param_takes_nil_array`) from
inside `cr_gap_read_ok`'s argument-position arm, instead of consulting a mark.
