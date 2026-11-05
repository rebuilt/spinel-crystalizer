# `zip` on a union receiver, and Ruby's padding

Iteration 638 (2026-11-04), M3 item: the BUILDFAIL row `zip_many_operands`.

## Hypothesis

Two seams: `[[0,1], "s"][0].zip(…)` has the type `Array(Int64) | String` and no
single Crystal `zip`; and Crystal's concrete `Array#zip` raises IndexError when
an operand is SHORTER than the receiver, while Ruby pads every shorter operand
with nil. The emitter keeps the concrete form for all-Array calls (to avoid
widening every element to nilable), so a call with statically shorter literal
operands must choose `zip?`.

## Commands and probes

```
bin/spinel --target crystal test/zip_many_operands.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/zip_many_operands.rb > ref.out; diff -u ref.out got.out
```

Probed Crystal: `[0].zip([1,2])` is fine (a longer operand is truncated), but
`[0,1].zip([3])` raises IndexError; `zip?` pads and accepts any number of
operands (an 18-operand probe matched Ruby's shapes).

## Change

- A poly/union `zip` (no block) routes through `sp_zip_any`: an Array arm uses
  Crystal's padded `zip?(*others).map(&.to_a)` (Ruby's pair Arrays), anything
  else raises Ruby's NoMethodError.
- In the typed Array arm, a statically shorter literal operand (a fresh array
  literal or a local bound to one, via `cr_lit_array_len`) selects the `zip?`
  padding form; only a shorter operand needs it.

## Result

The target is byte-identical to CRuby. Manifest delta is 3 programs
(`test_array_zip_empty_hash_arg` keeps its PASS, `test_issue_3223` stays
BUILDFAIL); the targeted run moves the target **BUILDFAIL→PASS**, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,549 / DIFF 37 / BUILDFAIL 295**.
