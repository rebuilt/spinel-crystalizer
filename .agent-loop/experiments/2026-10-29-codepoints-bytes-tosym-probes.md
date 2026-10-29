# 2026-10-29 — three cheap-tail probes, all blocked by deeper gaps (no source change)

The remaining small name buckets were tried end-to-end this iteration; each is
now blocked by a *different* construct, so none is landable without the value
model it points at.

## `String#codepoints` (block form and blockless)

Probed: Crystal's `String#codepoints` (blockless) matches Ruby's
`[97, 233, 8364, 128512]`, but `each_codepoint { }` answers nil where Ruby's
`codepoints { }` answers the **receiver**. An arm was implemented with
`(recv).tap { |t| t.each_codepoint { ... } }` and a `.to_s` bridge for a
mutable-buffer receiver.

Measured on the two codepoints programs: `test_string_codepoints_block` still
refuses — its line 21 is `"é".b.codepoints { }`, i.e. it needs **`String#b`**
(the encoding model, where `.b` carries ASCII-8BIT) — and
`test_gc_str_arg_rooted` turned REFUSED→BUILDFAIL on the `.bytes` element type
below. Reverted (0 PASS, 1 conversion).

## `String#bytes` → `Array(Int64)`

`Crystal`'s `bytes` is `Array(UInt8)`; Ruby's is Array of Integer, and the
remaining failure in `test_gc_str_arg_rooted` is exactly
`Array(Array(Int64))#<< given Array(UInt8)`. Emitting `.bytes.map(&.to_i64)` is
exact (probed: `"hi".bytes.sum` 209 in both) and was measured over all 149
programs using `.bytes` — **no status change at all** (13 PASS before and
after; `test_gc_str_arg_rooted` refuses earlier on a `yield` whose block
parameter is Int32 where the argument is Int64). Reverted: churn without gain.

## `String#to_sym` / `#intern` (67 REFUSED programs)

Crystal 1.21 has no `String#to_sym` at all (probed: "undefined method 'to_sym'
for String"; symbols are compile-time), and a runtime-created symbol needs an
interning table — the same class of change as the Proc/Complex value models.
Parked with the other representation rungs, not attempted.

## State

No source change; the tree stays at the iteration-229 state. Expected at HEAD:
**PASS 1,099**, DIFF 69, BUILDFAIL 349, REFUSED 6,420. The next useful rungs
are all value-model work: the boxed-parameter/union-receiver path (the
BUILDFAIL tail and the poly-boundary IO trio), a string encoding/`String#b`
model, or the dynamic-symbol table.
