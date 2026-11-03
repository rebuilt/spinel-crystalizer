# 2026-11-03 — `first(n)` / `last(n)` answer Ruby's negative-count error (1 DIFF→PASS)

## Item

`test_poly_array_readers` differed on one line:

```ruby
def neg_first(a) = a.first(-1)
begin; neg_first([1, "a", :b]); rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"     # CRuby "negative array size"
```

Crystal raises `ArgumentError("Negative count: -1")` from array.cr.

## Measured first

The program's receiver is a POLY parameter, so the emitter's Crystal type per
instantiation can be an Array **or a lazy Iterator** (`step`, `cycle`), and
Crystal's `Iterator#first(n)` answers ANOTHER ITERATOR — the first generic helper
form therefore regressed two baselined PASSes (`test_boxed_endless_float_step`,
`test_cycle_boxed_receiver_reader_owner` printed a `FirstIterator` object). A
second form that restricted the helper to `Array` failed to compile for those
receivers instead.

## Landed

A gated helper pair taking an untyped receiver, raising Ruby's text on a negative
count and MATERIALIZING the lazy answer:

```crystal
def sp_arr_head(a, n : Int) : Array
  raise ArgumentError.new("negative array size") if n < 0
  a.first(n.to_i32).to_a
end
def sp_arr_tail(a, n : Int) : Array
  raise ArgumentError.new("negative array size") if n < 0
  a.last(n.to_i32).to_a
end
```

`first`/`last` with ONE integer argument on an array/obj-array/POLY/UNKNOWN
receiver (and not a lazy window chain) emit it; the receiver is parenthesized so a
multi-line receiver parses. `Array#first(n).to_a` is the array itself, and an
Iterator's lazy answer is materialized — which is also what the emitter's
`cr_emit_recv` already does for window chains.

## Measured

Manifest delta is 21 programs; all 21 were re-run through the corpus harness
against the adopted baseline: **`test_poly_array_readers` DIFF→PASS**, **no
regressions** (the two programs the first two forms had broken are PASS again).
Its inventory row is owed to the next adoption.
