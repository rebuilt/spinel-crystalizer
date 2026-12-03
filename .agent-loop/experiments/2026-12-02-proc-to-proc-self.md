# 2026-12-02 — `Proc#to_proc` on a Proc value is the proc itself

Item: iteration 22, `test/proc_to_proc_self.rb` (Ruby #3687 semantics).

## Hypothesis

Ruby's `Proc#to_proc` answers the receiver, so a `.to_proc` hop between a proc
literal (or a local bound to one) and its use is transparent:

```ruby
p(->(x) { x }.to_proc.call(3))
l001 = ->(x) { x }; p l001.to_proc.call(3)
p l001.to_proc.arity
p l001.to_proc.lambda?
pr = proc { |x| x * 2 }
p pr.to_proc.call(4)
p [1,2].map(&l001.to_proc)
```

At HEAD the file refused with three reasons (`a lambda/proc` at lines 1 and 2,
`method 'proc' is not in the Crystal subset` at line 5). Both proc-literal scans
(`cr_proc_local_uses_ok` and the inline `.call` arm of `cr_scan_proc_literals`)
only recognised a use that was a direct `.call` / `&` on the literal, so the
`to_proc` hop hid every use and the literal was never pinned.

Crystal's `Proc` has `arity` (the parameter count) but no `to_proc` and no
`lambda?`:

```
$ crystal eval 'f = ->(x : Int32) { x }; p f.arity; p f.lambda?; p f.to_proc'
1
Error: undefined method 'lambda?' for Proc(Int32, Int32)
Error: undefined method 'to_proc' for Proc(Int32, Int32)
```

The analyzer already rewrites `&p.to_proc` to `&p` when `infer_type(p)` is
`TY_PROC` (analyze.c:10798), but it leaves the to_proc node orphaned in the
table (no ref points at it any more), which the use scan has to ignore.

## Change

* `cr_proc_to_proc_hop()` recognises a zero-argument, blockless, non-safe-nav
  `to_proc` call and answers its receiver (only callers that already know the
  receiver is a proc value use it; `Hash#to_proc` and `Symbol#to_proc` keep
  their own arms).
* `cr_proc_local_uses_ok` and the inline scan look through the hop, accepting
  `.call`, a static `arity`/`lambda?` read, a `&x.to_proc` block argument, and
  an orphaned hop (the analyzer's rewrite); `cr_proc_receiver_literal` does the
  same so `.call` target resolution and the lenient-arity arm see the literal.
* the emitter spells a `.to_proc` on a pinned proc value as the value itself,
  and folds `lambda?` from the literal's flavour (`arity` keeps Crystal's own
  `Proc#arity`, which agrees for the plain-required shapes a pinned literal can
  spell; `cr_proc_params` refuses every optional/rest shape).

## Measurements

* Targeted emit/build/run of the test: byte-identical to CRuby.
* All 85 corpus programs that mention `to_proc`, through
  `scripts/crystal_corpus.sh`: 85 results, zero regressions; the only status
  changes are the target `REFUSED -> PASS` and the two already-gained n207
  programs (the 17:12:31 baseline predates that commit).
* Emission manifest delta is exactly `test_proc_to_proc_self` (refused ->
  emitted hash).

## Conclusion

Landed. `Symbol#to_proc` and the `&:sym` desugar were not touched.
