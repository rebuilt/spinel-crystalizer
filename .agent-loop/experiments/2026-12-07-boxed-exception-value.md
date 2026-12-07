# 2026-12-07 — a rescued exception kept as a VALUE (phase n313)

## Hypothesis

`test/raise_boxed_cause.rb` is a BUILDFAIL because `errs << e` boxes a rescued
exception and Crystal's `Exception` is not a member of `SpValue::Raw`:

```
Error: expected argument #1 to 'sp_box' to be (Bool | Float64 | Int64 | SpObject |
SpStr | SpValue | String | Symbol | Nil), Array(T), Hash(K, V), Int32, Range(B, E),
SpValue, T.class or Tuple(*T), not Exception
```

Hypothesis: a wrapper class + one `sp_box` overload + an unwrap at the `cause:` seam
makes the program answer CRuby, without widening `SpValue::Raw` (which would re-shape
every box in the program). Second hypothesis (from the first hand-patch's answer): the
program's remaining seam is the analyzer's `first` → `[0]` lowering
(`src/analyze_desugar.c:7704-7773`), where Crystal's `Array#[]` raises past the end and
Ruby answers nil.

## Experiment 1 — hand-patch the emitted program

`bin/spinel --target crystal test/raise_boxed_cause.rb -S > rbc.cr`, then append the
three pieces by hand (the same text later emitted):

```crystal
class SpExcBox < SpObject
  getter exc : Exception
  def initialize(@exc : Exception); end
end
def sp_box(v : Exception) : SpValue
  SpValue.new(SpExcBox.new(v))
end
```

with `sp_raise_cause(e, cv)` opening the box (`c : Exception?` built from `cv`, the
TypeError test reading `cv`). `/tmp/opencode/i27/rbc2.cr` builds and answers line 1
`["b", "a"]` — CRuby's — so the box and the unwrap are right. Line 2 stayed wrong:

```
--- ref   ["c", nil]
+++ got   ["Index out of bounds", nil]
```

`first_of(xs)` is emitted `xs[0_i64]` (the analyzer rewrote `xs.first`), so
`first_of([])` raises `IndexError` where Ruby answers nil — the arm must live in the
index read, not in `first`.

## Experiment 2 — the emitter pieces, and where the gated prelude must go

First attempt placed `SpExcBox` with the other gated prelude blocks (~line 71070). It
was NOT emitted although the flag was set: that region is built BEFORE the program body,
while the flag is set at the boxed store inside `cr_emit_boxed`. Moving the block down
next to the `sp_raise`/`sp_raise_cause` helpers — which are emitted after the body —
emits it (Crystal resolves a def's constants when the def is typed, so a helper block
after the statements is fine; `rbc2.cr` proves the position works).

## Experiment 3 — the boxed carrier's out-of-range read, and its trap

The read arm emits `((recv)[i]? || SpValue.new(nil))`: the element type IS `SpValue`, so
the answer is Ruby's nil and the type does not widen. Gate:
`argc == 1 && block < 0 && !nil_ok && (TY_POLY_ARRAY | TY_UNKNOWN) &&` an `TY_INT`
non-Range index && `cr_recv_pin_kind(recv) == 1` && not a `do...end` block-call receiver.

Two traps, both measured:

* `!block` is wrong here — "no block" is `-1`, so the arm never fired; the surrounding
  arms all use `block < 0`.
* The `!g->nil_ok` half of the gate is NOT cosmetic. Without it the arm also rewrote
  reads in a nil-tolerant context and the baselined PASS
  `test/and_nullable_container_poly` (`items = @holder&.items; items && items[idx]`) went
  **PASS → DIFF**: a `SpValue` holding nil is TRUTHY in Crystal, so `peek(5)` printed
  `got ` where Ruby prints `none`. With the gate that program does not emit differently
  at all (as do four others: `ivar_set_array_widen`, `nested_ensure_self`,
  `polyarray_insert_delete_at`, `singleton_parent_object_poly_dispatch`).

## Verdict — landed

Manifest delta 26 programs (n312's three `system` rows + 23 moves). All 26 re-ran
through `scripts/crystal_corpus.sh`: 20 PASS / 6 BUILDFAIL, and against
`test/crystal_corpus_baseline.txt` the only transitions are the two n312 `system`
PASSes, its one `REFUSED → BUILDFAIL` exposure, and

| program | before | after |
|---|---|---|
| `raise_boxed_cause` | BUILDFAIL | **PASS** (byte-identical to CRuby 4.0.9) |

0 PASS regressions, 0 new DIFF, `crystal_agent_gate.sh` green (agree=180 refuse=18
diverge=0, inventory clean at 38 rows). HEAD expects **2,730 PASS / DIFF 38 /
EXITDIFF 2 / BUILDFAIL 129 / REFUSED 6,260**.

The six held BUILDFAILs are already-parked seams, all measured this turn:
`byref_param_captured_by_lifted_block` (`undefined method 't' for SpValue`),
`cls_fact_merge_into_receiver` (`'foo' for (A | SpValue)`),
`poly_container_stores_own_element` (`'<<' for (SpValue | Nil)`),
`poly_attr_reader_shadows_builtin` (`sp_first_any` has no `SpValue` overload),
`object_array_iterators` (`Int64#+` given an `SpValue`) and
`system_splat_kernel_receiver` (`Process.wait`, measured worth 0 PASS).
