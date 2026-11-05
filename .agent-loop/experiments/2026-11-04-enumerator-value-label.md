# The first-class Enumerator value: its inspect label and a stored `with_index` (4 DIFF→PASS)

Date: 2026-11-04 (iteration 656)
Item: `STATE.md` frontier (3), the RE-ITERABLE enumerator value
(`enumerator-values` / `blockless-enumerator-value` DIFF family).

## Hypothesis

The three/four enumerator DIFFs differ in exactly two ways:

1. `p <enumerator>` prints the SOURCE collection where Ruby prints
   `#<Enumerator: [1, 2, 3]:each>` — the emitter spells the chain as the
   collection (`tap`, or the blockless `each` iterator, which is also the
   collection when inspected).
2. A STORED enumerator's `with_index { }` answers `nil` (Crystal's
   `Iterator#with_index`), where Ruby answers the source receiver of its `each`.

Both need only the (source, method-label) pair, and every corpus program in the
family pulls its enumerator from a LITERAL array/range — so no re-evaluation of
a side-effecting source is needed.

## Commands and results

```sh
bin/spinel --target crystal test/enumerator_each_entry_receiver.rb -S > a.cr
crystal build --release -o a.bin a.cr; ./a.bin | diff -u test/enumerator_each_entry_receiver.rb.expected -
```

Before: lines 1-3 print `1..3`, `[1, 2, 3, 4, 5]`, `[1, 2, 3]`.
After:  `#<Enumerator: 1..3:each>`, `#<Enumerator: 1..5:each>`,
        `#<Enumerator: [1, 2, 3]:each>` — byte-identical to CRuby.

`test_enum_reverse_each_answer` likewise differs only on its first three
`p(…reverse_each { })` lines; `test_enum_with_index_value` differs only on the
two `v = e.with_index(…) { }` / `w = e.with_index { }` lines, which printed
`nil` and now print `[1, 2, 3]`.

`test_enumerator_block_returns_self` (a fourth program of the same family) had
the identical label defect and also turns PASS.

## What the AST actually holds (measured, not assumed)

* `desugar` renames `each_entry { }` to `each` and records the ENUMERATOR
  receiver on `enum_self_result`; the `recv.m.each { }` fold then drops the
  intermediate call, so the blockless `(1..3).each` only survives in the
  marker.
* `reverse_each` on a blockless enumerator gets an interposed `to_a` carrying
  `enum_recv=1`, whose value is its own receiver (the Enumerator).
* The stored blockless call (`e = [1, 2, 3].each`) is emitted as Crystal's
  `[1, 2, 3].each()` iterator.

Both markers are treated as transparent hops by `cr_enum_value_src`, which
walks block forms of `reverse_each`/`each_slice`/`each_cons`/`each_entry` down
to the blockless `each`/`each_index`/`each_with_index` over a literal.

## Change

* `cr_enum_literal_source` / `cr_enum_value_src` / `cr_enum_local_src`: the
  Enumerator-value predicate (source node + label), transparent over the two
  desugar markers.
* `cr_emit_enum_label`: at a `p`/`puts`/`print` argument that is an
  Enumerator value, emit
  `SpClassName.new("#<Enumerator: " + (<src>).inspect + ":<label>>")` — the
  `SpClassName` shim already writes its name for both `inspect` (p) and `to_s`
  (puts/print). A non-local chain is emitted first so its blocks still run.
* `cr_emit_with_index`: a local bound to such a value, in the block form,
  emits `(tmp = <src>; tmp.each_with_index(<off>.to_i32) { … }; tmp)`, Ruby's
  answer (the source receiver) instead of Crystal's Nil.

## Validation

* Emission manifest delta: exactly 4 programs (the four above) — nothing else
  in 9,159 can move.
* Targeted run of every `*enum*` program (291): 27 PASS / 5 BUILDFAIL / 259
  REFUSED, and the status diff against the baseline is exactly the 4
  DIFF→PASS rows; **0 regressions**.
* `JOBS=12 bash scripts/crystal_agent_gate.sh`: green (ledger agree=107
  refuse=19 diverge=2).

Counts at HEAD: **PASS 1,566 expected / DIFF 33 / EXITDIFF 2 / BUILDFAIL 284 /
REFUSED 7,274**. The four inventory rows stay until the driver's full run
re-baselines (they are still DIFF in the committed baseline).

## Rejected alternatives

* Boxing the enumerator into a real `SpEnum` value (the "SpEnum-at-the-fold"
  shape): correct for arbitrary sources, but a runtime/prelude change that
  re-emits every program, and no corpus program needs a non-literal source.
* Handling `e.inspect`/`e.to_s` receivers: those answer a String, so the
  `SpClassName` shim would print unquoted inside `p v.inspect`. Left out; the
  two corpus tests use `p` directly.
