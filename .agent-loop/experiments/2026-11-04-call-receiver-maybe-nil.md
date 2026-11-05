# A user-method CALL receiver asserts its maybe-nil result at the use site

Iteration 651 (2026-11-04), M3 item: the rest of the maybe-nil return model —
a CALL receiver, not only a local.

## Hypothesis

`def maybe(b) = b ? [1] : nil` makes Crystal infer `T | Nil` for the call's
value even though the analyzer typed it `T`. Iteration 648 landed the assert for
a local bound to such a call (`x = maybe(1); x.m`); the direct call receiver
(`maybe(1).m`, `s.set(x).name`) still emits the raw union and fails to compile.
The same `.not_nil!` at a non-nil-tolerant receiver position is correct: Ruby
raises `NoMethodError` on the nil, and the assert raises before the doomed call.

## Commands and probes

```
bin/spinel --target crystal test/setter_value_nil_into_typed_writer.rb -S > p.cr
crystal build --release -o p.bin p.cr     # undefined method 'name' for Nil
ruby test/setter_value_nil_into_typed_writer.rb > ref.out
./p.bin > got.out; diff -u ref.out got.out
```

The first attempt let `cr_local_write_may_nil()` accept a `CallNode` directly;
that also widened the **concat** nil guard, which re-emits its argument as the
nil test and reordered evaluation (`test_array_concat_receiver_order`,
`test_concat_source_evaluated_once`, `test_tap_void_receiver` regressed, plus a
PASS→BUILDFAIL). Refactored into a separate `cr_call_may_nil(call)` used only
from `cr_emit_recv`, and restricted it to a receiver whose analyzer type is a
user object (`ty_is_object`), leaving the concat arm's local-only predicate
untouched.

## Result

Manifest delta is 32 programs: 25 keep their PASS, 7 keep their BUILDFAIL, and
two **BUILDFAIL→PASS** — `test_setter_value_nil_into_typed_writer` (the
`Story#set` tail is its assigned value) and `test_nil_tested_recv_root`
(`parent.churn(arg)`, `parent`'s tail is `nil` on the >100 branch) — **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Expected at HEAD **PASS 1,559 / DIFF 37 / BUILDFAIL 286**.
