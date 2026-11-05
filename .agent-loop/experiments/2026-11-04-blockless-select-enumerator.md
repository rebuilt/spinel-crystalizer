# Blockless `select`/`reject` answers Ruby's Enumerator (1 BUILDFAIL→PASS)

Date: 2026-11-04 (iteration 657)
Item: `STATE.md` frontier (11), the BUILDFAIL frontier — taken from the buildfail
survey's singleton list (`wrong number of arguments for 'Range(…)#select'`,
`test_issue_3062`).

## Hypothesis

Ruby's blockless `select`/`reject`/`find_all`/`filter` answers an Enumerator
over the receiver's own elements: until a block is given, its `each` re-runs the
method with the given block, so `next` walks every element and `class` is
Enumerator. Crystal's `Array#select`/`Range#select` refuse to be called without
a block, so the blockless call was a build error — and Crystal's blockless
`each` (`x.each` → `Iterator`) IS that same enumerator, with `next`, `class`
(via the class-value arm), `to_a` and later `map { }` all agreeing.

## Commands and results

```sh
bin/spinel --target crystal test/issue_3062.rb -S > p.cr
crystal build --release -o p.bin p.cr     # before: "wrong number of arguments
                                          #  for 'Range(Int64, Int64)#select'"
./p.bin | diff -u test/issue_3062.rb.expected -
```

Before: build error at `x = (1_i64..3_i64).select()`.
After: byte-identical to CRuby —
`Enumerator, 1, Enumerator, Enumerator, [1, 3], [2], [2, 3]`.

The emitted lines are `x = (1..3).each`, `p(SpClassName.new("Enumerator"))` for
the four `.class` reads, and `x.not_nil!.next()`.

## Change

* `cr_emit_call_special`: a blockless, argument-less `select`/`reject`/
  `find_all`/`filter` on a concrete Array/object-array/Range (no user override
  by `cr_user_method_ok`) emits `<recv>.each`.
* `cr_blockless_enum_sel` / `cr_local_binds_blockless_enum_sel`: the same shape
  (immediate or through a single-write local) in the `.class` arm renders
  `SpClassName.new("Enumerator")`, as the blockless `Range#sort_by` sibling
  already does.

## Validation

* Emission manifest delta is EXACTLY one program (`test_issue_3062`) — no other
  program in 9,159 emits a blockless select/reject on an Array/Range, so nothing
  else can move.
* A 345-program subset of every test source mentioning select/reject/find_all/
  filter reports 31 PASS and the status diff is exactly
  `test_issue_3062: BUILDFAIL → PASS`; **0 regressions**.
* `JOBS=12 bash scripts/crystal_agent_gate.sh`: green (ledger agree=107
  refuse=19 diverge=2).

Counts at HEAD: **PASS 1,567 expected / DIFF 33 expected / EXITDIFF 2 /
BUILDFAIL 283 expected / REFUSED 7,274**. No inventory row (the target was a
BUILDFAIL, not a DIFF); the baseline is re-baselined by the driver's next full
run.

## Note on scope

The same predicate does not extend to `p (1..3).select` (Ruby's
`#<Enumerator: 1..3:select>`); that would be a label case for iteration 656's
`cr_enum_value_src`, whose base set is deliberately the `each` family. No corpus
program needs it today.
