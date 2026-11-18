# `instance_exec` with no arguments (zero-argument block over a field-less class)

Date: 2026-11-17 (driver iteration 21)

## Hypothesis

The 872 `instance_eval`/`instance_exec` arm requires `argc >= 1` for
`instance_exec`, so a zero-argument `receiver.instance_exec { ... }` never
reaches it and is emitted as a plain Crystal call — which does not exist
(`undefined method 'instance_exec' for BorrowedResult`). Ruby's
`Object#instance_exec` with no arguments is the `instance_eval` shape: the
block runs with SELF rebound to the receiver and no parameters. The arm already
has that branch (`argc == 0` emits an inline `(begin; __spieN = recv; body; end)`),
so allowing `argc == 0` should be enough for a block that reads no ivar.

## Command

```sh
bin/spinel --target crystal test/route_dispatch_instance_exec.rb -S   # before
# condition: (instance_eval && argc==0) || (instance_exec && argc>=1)
```

Emitted before the change: `receivers[1_i64].as(BorrowedResult).instance_exec() do ... end`
→ `Error: undefined method 'instance_exec' for BorrowedResult`.

## Result

Widening the condition to `(instance_eval || instance_exec)` (argc 0 included,
`pn != argc` still checked) makes the arm fire: the block body is `source`, a
local read, so `self_subst` is never used and nothing about `BorrowedResult`
(which has no fields) matters.

- `test/route_dispatch_instance_exec` REFUSED → **PASS**, byte-identical.
- `test/instance_exec_cached_candidates` REFUSED → **PASS** (a second program
  the same widening unblocks; it was REFUSED at the baseline with no manifest
  entry, so the emitted hash is new).
- Manifest delta is EXACTLY those two programs (`crystal_emission_manifest.sh
  generate` diff: 2 lines), so no other program's emission changed.
- 108-program `instance_exec` subset: 5 PASS / 103 REFUSED, both targets PASS,
  0 regressions.

## Conclusion

The 872 arm's `argc >= 1` restriction was the whole obstacle for the
substitution-free shape. An ivar-reading zero-argument block still hits the
existing named refusal (`ok = 0` on an `InstanceVariableRead/WriteNode`), which
is unchanged — that shape remains the `CrGen.self_subst` family and no corpus
program regressed on it.
