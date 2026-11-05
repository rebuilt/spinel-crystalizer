# `Array.new(n) { |i| … }` binds its index as an Integer (3 BUILDFAIL→PASS)

Date: 2026-11-05 (iteration 679)
Item: `STATE.md` frontier (9), the BUILDFAIL frontier — the survey's
`expected argument #1 to 'Array(Array(Int64))#<<' to be Array(Int64), not
Array(Int32)` (`test_ivar_recv_before_call_arg`).

## First measurement

`junk = []; 200.times { |k| junk << Array.new(64) { |q| q + k } }` emitted

```crystal
junk : Array(Array(Int64)) = [] of Array(Int64)
200_i64.times() do |k|
  junk << (Array.new(64_i64) do |q|
    q + k          # both Int32 in Crystal -> Array(Int32)
  end)
end
```

Crystal's `Array.new(n) { |i| }` yields the index as **Int32** while Ruby's is an
Integer (this backend's Int64), so the element arithmetic stayed Int32 and the
`Array(Array(Int64))` slot rejected the result. The same shape drives the
`Array(Array(Int64))#<< … not Array(Int32)` cluster.

## Change

`cr_emit_block`: when the call is `Array.new` on the Array constant and the block
has a positional parameter, the parameter is emitted through a temp
(`__spaiN`) and the real parameter is bound as `i = __spaiN.to_i64` at the top of
the block. (The declaration was first written as a bare array test — `if
(array_new_idx && i == 0)` — which is always true for an array's address and
blanked EVERY block parameter; caught by building the target, fixed to
`array_new_idx[0]`.)

## Validation

* `test_ivar_recv_before_call_arg` is byte-identical to CRuby.
* Manifest delta 13 programs; all were emitted and run: 10 PASS, 3 BUILDFAIL (at
  their baseline statuses) and **three** transitions —
  `test_ivar_recv_before_call_arg`, `test_generator_element_cycle` and
  `test_reader_operands_pure_read`, all **BUILDFAIL→PASS** — with **0
  regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,586 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272
expected / REFUSED 7,267**. No inventory row (all targets were BUILDFAILs).
