# A blockless Range#each external iterator gets Ruby's next/peek/rewind
(iteration 735, 2026-11-05)

## Item

STATE frontier item (3): the re-iterable enumerator value (`peek`/`rewind`;
`test_issue_3229`).

## Measurement

```
e = (1..).each
p e.next; p e.peek; e.rewind; p e.next
g = (1..3).each
p g.next; p g.next; p g.next
p (g.next rescue $!.class)     # StopIteration
```

Crystal's `(1..).each` is a `Range::ItemIterator` with `next` but no
`peek`/`rewind`, and its `next` returns the `Iterator::Stop` sentinel at the
end instead of raising `StopIteration`. The endless range cannot be
materialized into the runtime `Enumerator(T)`, so the wrapper has to hold the
RANGE and re-create its iterator on rewind.

## Experiment

A hand-written runtime class validated the shape:

```crystal
class SpIterRange(B, E)
  @src : Range(B, E)
  @it : Iterator(B)
  @buf : B?
  @has : Bool
  ...
  def take_next
    v = @it.next
    raise StopIteration.new("iteration reached an end") if v.is_a?(Iterator::Stop)
    v
  end
  def next   # buffered value first, else take_next
  def peek   # fill @buf with take_next without consuming
  def rewind # @it = @src.each; @has = false; self
end
```

`Iterator#next` returns `T | Iterator::Stop`, so the sentinel check is what
turns exhaustion into Ruby's StopIteration; assigning `@src.each` to
`@it : Iterator(B)` is a widening the compiles (a Proc restriction would not
have accepted the iterator type).

## Change

`cr_range_iter_local` recognises a local bound to a blockless `RANGE.each`
whose every read is a zero-argument `next`/`peek`/`rewind` receiver; the
statement emitter wraps that binding as `SpIterRange.new(range)`. Any other
use keeps Crystal's native iterator, so no other program's text changes. The
runtime class is emitted behind `uses_sp_iter_range`.

## Result

Manifest delta exactly ONE program: `test_issue_3229` **BUILDFAIL→PASS**,
byte-identical to CRuby (next/peek/rewind sequence, the StopIteration class
after the exhausted `(1..3)`). No PASS regression, no new DIFF. Gate green
(manifest PASS, inventory PASS at 32 rows with the stale `display` row; the
difference ledger PASSed separately with agree=108 refuse=19 diverge=2).
Counts at HEAD expected: **PASS 1,635 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 262 /
REFUSED 7,229**.
