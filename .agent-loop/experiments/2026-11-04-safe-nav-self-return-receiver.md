# A safe-navigated self-returning iterator answers its receiver

Iteration 617 (2026-11-04), M3 item: the DIFF row
`test_safe_nav_arg_iterators` (family `blockless-enumerator-value`).

## Hypothesis

Ruby's self-returning iterators (`each_slice`, `each_cons`, `each`,
`each_with_index`, ...) answer their RECEIVER when given a block. The generic
safe-navigation path emits `recv.try { |t| t.m(args) { block } }`, and
Crystal's Array/Hash `each_slice`/`each_cons` with a block answer Nil, so
`v&.each_slice(2) { }` printed nil instead of `v` (the test's first four lines
were nil on a non-nil receiver; the nil-receiver lines were already right).

## Commands and probes

```
bin/spinel --target crystal test/safe_nav_arg_iterators.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/safe_nav_arg_iterators.rb > ref.out; diff -u ref.out got.out
```

Emitted before the change:

```
p((v.try { |__cr_sn0| __cr_sn0.each_slice(2_i64) do |s| s end }))
```

The first four outputs were nil; the four nil-receiver outputs already agreed.

## Change

In the safe-navigation arm, a call to a self-returning iterator with a block
wraps the call in `tap`:

```
recv.try { |t| t.tap { |r| r.each_slice(2) { } } }
```

so the non-nil arm answers the receiver exactly as Ruby does. The wrap is
skipped when the block subtree contains a `break` (Ruby's answer is then the
break value). The break test is the depth-limited `cr_node_has_kind`; the
unbounded `cr_subtree_has_kind` segfaulted on this safe-nav subtree (a cycle
in the node refs), which the depth cap handles.

## Result

Manifest delta is exactly the target (1 program, HASH-only). The one-program
corpus run is PASS (was DIFF), byte-identical to CRuby. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD **PASS
1,534 / DIFF 42 / BUILDFAIL 305**; the inventory row stays until the next
full-run adoption removes it.
