# n162 — `fetch` with a block on a poly/union receiver

Item: `test/poly_fetch_block_param_after_read` (the exposure iteration n160 left).

## Measured at the n161 HEAD

```
bin/spinel --target crystal test/poly_fetch_block_param_after_read.rb -S > /tmp/exp/fetch/prog.cr
crystal build --release /tmp/exp/fetch/prog.cr
  Error: expected argument #1 to 'Array(Int64)#fetch' to be Int, not Float64
```
The emitted receiver is `sp_nil_recv(x, "fetch")`, whose static type is
`Hash(String | Symbol | Int64, Int64) | Array(Int64)`: the union has no single
`fetch`, and neither member accepts every key kind this program sends
(`2.5`, `nil`, `true`, `[1,2]`, `1..3` are Ruby MISSES on the Hash and calls to
the block with the key itself).

## Probes (`/tmp/exp/fetch/probe*.cr`)

1. Two overloads — `Hash(K2,V2)` and `Array(T)` — each with
   `&block : K -> U forall K` — plus a catch-all: build fails with
   `BUG: missing var __temp_872` in the Crystal compiler whenever the block body
   is an ARRAY LITERAL (`[k, k.to_s]`, `[k, 1]`, `[k]`), probed by bisecting the
   block bodies (`bug1.cr` … `bug5.cr`). Not the return type (`: SpValue` also
   fails), not the block restriction (`: Int64` also fails).
2. ONE method with a run-time `if x.is_a?(Hash) … elsif x.is_a?(Array) … else
   raise` builds and answers CRuby exactly (`probe7.cr`):
   `18 3.5 4 [9, "9"] "nil" "yes" 2 6 7 15 20 7.5`.
3. A zero-parameter block (`{ :none }`) is accepted against `&block : K -> U`.

Two more CRuby measurements (`ruby -e`):
* `[1,2].fetch(2.5) { |i| i*3 }` answers `7.5` — Ruby converts the index with
  `to_int`, so a Float truncates and the block receives the ORIGINAL Float.
* the non-index TypeErrors: ``no implicit conversion from nil to integer`` for
  nil (different wording) and ``no implicit conversion of true into Integer``
  for the rest.

## Conclusion

Emit `sp_fetch_any(receiver, key) { block }` from a gated arm: one unrestricted
helper with a runtime kind dispatch (Hash arm scans for Ruby's `eql?`-class key
match and yields the KEY; Array arm converts via `to_int` and yields the INDEX
on a miss; else Ruby's `undefined method 'fetch'` NoMethodError). Key equality
reuses `sp_eql` (class-strict numbers), so `uses_eql` is set with the helper.

## Result

Landed; see the phase entry in docs/internals/crystal-backend.md.
