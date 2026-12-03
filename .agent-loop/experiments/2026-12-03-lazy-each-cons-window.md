# A lazy `each_cons`/`each_slice` window on an endless chain (n229)

## Question

`test/issue_3313_lazy_each_cons.rb` refused at its two ENDLESS lines with
`method 'lazy' is not available on this receiver (Crystal's Range has no lazy)`.
Is a gated Iterator window the cheapest way to claim them, and what exactly does
Ruby answer?

## Probe (`/tmp/exp/lazy-window/probe.rb`, CRuby)

```
p((1..Float::INFINITY).lazy.each_cons(2).first(3))   # [[1,2],[2,3],[3,4]]
p (1..5).lazy.each_cons(0).first(2)                  # ArgumentError "invalid size"
p (1..5).lazy.each_cons(-1).first(2)                 # ArgumentError "invalid size"
p (1..5).lazy.each_slice(0).first(2)                 # ArgumentError "invalid slice size"
p (1..5).lazy.each_cons(2.5).first(2)                # [[1,2],[2,3]]  (truncates)
p (1..5).lazy.each_cons("2").first(2)                # TypeError "no implicit conversion of String into Integer"
p((1..10).lazy.each_slice(3).first(2))               # [[1,2,3],[4,5,6]]
p((1..5).lazy.each_cons(7).to_a)                     # []
```

A second probe showed the raise happens at CONSTRUCTION (`e = (1..5).lazy.each_cons(0)`
raises before any walk), so the helper validates the size when it is built.

Crystal probe (`/tmp/exp/lazy-window/w3.cr`):

- `Iterator#each_cons(n)` without a block: "expected to be invoked with a block".
- A `struct SpLazyWindow(T)` holding `@src : Iterator(T)` is rejected:
  `recursive struct Iterator::MapIterator(SpLazyWindow(Int64), …) detected`
  (the abstract `Iterator(T)` union admits an iterator over the window itself).
  `class SpLazyWindow(T)` with `include Iterator(Array(T))` compiles and walks
  correctly: `first(3)`/`map { |a,b| }`/`first(7)` (`[]`) all match CRuby.

## Result

Three corpus programs go REFUSED→PASS (`test_issue_3313_lazy_each_cons`,
`test_issue_3318_lazy_each_cons_chain`, `test_issue_3323_lazy_var_each_cons`),
0 PASS regressions over the 65-program `.lazy` subset (24 → 27 PASS, measured
against a binary built from the pre-change tree). Manifest delta is exactly
those three programs.

Two measured traps:

1. the eager window-chain materialization (`<consumer> { }.to_a`) applied to an
   ENDLESS chain, which made `first(3)` walk an infinite stream and HUNG the
   built program — the arm now skips an endless receiver;
2. a middle `.lazy` was not transparent in either up-walk, so
   `(1..INF).lazy.each_cons(2).lazy.select { }.first(2)` refused; both walks now
   step over it.

## Not claimed

`test_issue_3324_lazy_var_each_cons_relazy` line 4 re-lazifies a FINITE stored
chain (`s2.each_cons(2).lazy.first(2)`). Claiming it needs the blockless-window
arm to recognise a local whose emitted value is the materialized Array (the
analyzer types it Enumerator), so it keeps its refusal; a first attempt that
merely claimed the middle `.lazy` emitted `sp_nil_recv(s2, "each_cons")` over an
Array and was reverted.
