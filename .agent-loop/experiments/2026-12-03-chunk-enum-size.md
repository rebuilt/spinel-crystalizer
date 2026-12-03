# 2026-12-03 — a chunk-family Enumerator's nil size

Item (iteration 48, phase n233): `.size`/`.length` on a `chunk` block call
answers Ruby's nil (`test/chunk_family_size_nil.rb`, the handoff's "sole
obstacle").

## Hypothesis from the handoff

The handoff said `chunk_while`/`slice_when`/`slice_before`/`slice_after`
"already claim theirs" and that only `chunk` was refused, so a small
`size`-fold on a block-bearing `chunk` call would make the program PASS.

## Measurement (disproves the premise)

```
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/chunk_family_size_nil.rb -S
  -> 1 why: "method 'chunk' is not in the Crystal subset" (line 9)
```

With line 9 deleted the program emits, but its build DIVERGES:

```
crystal build --release -o /tmp/chunk_no9.bin /tmp/chunk_no9.cr
/tmp/chunk_no9.bin
1 2 2 0 0 2 1 2 2        # emitted (no line 9)
nil nil nil 2 2 nil nil 2 2   # CRuby
```

So the natives were NOT right: Crystal's `chunk_while` family answers a lazy
`Iterator` (probed `typeof` = `Iterator::ChunkWhileIterator`), whose `size` is
the chunk count, whose `to_a` is empty after a prior `size` drained it, and
which is single-use. Ruby's value is a re-iterable Generator-backed Enumerator
with a nil size.

A hand-written probe of the intended emission

```crystal
e = ([1, 2, 4].chunk_while() do |a, b| b == a + 1 end).to_a
p(nil)          # e.size
p(e.to_a.size)  # 2
p(e.to_a.size)  # e.count
```

printed `nil 2 2`, i.e. CRuby's answers, and the direct `(<receiver>; nil)`
probe printed nil for every family member while never running the block.

## Implemented (phase n233)

- `cr_chunk_family_call(g, id, with_chunk)` recognises a block-bearing,
  zero-argument chunk-family call on a typed Array receiver with no user
  method (`chunk` only where the call itself is not emitted).
- A `size`/`length` read of such a call emits `(<receiver>; nil)`: the receiver
  is evaluated once (as Ruby evaluates it), the block never runs (as Ruby's
  Enumerator#size does not run it).
- `cr_scan_chunk_enum_locals` marks a local whose single write is one of the
  four natives and whose every same-scope read is a zero-argument, blockless
  `size`/`length`/`to_a`/`entries`/`count`, with at least one size read. The
  write materializes the runs once as `(<call>).to_a` (re-iterable, like the
  Ruby Enumerator), and the local's size reads fold to nil.

## Result

`test/chunk_family_size_nil.rb` REFUSED → **PASS**, byte-identical to CRuby
(`nil nil nil 2 2 nil nil nil 2 2`). A 38-program subset of every corpus file
mentioning the family changes exactly that one row (0 regressions). The
emission manifest delta is exactly that one program (2,729 → 2,730 emitted).

## Follow-up measured

`test/unknown_typed_enum_value.rb` is now down to one EMISSION obstacle
(line 17 `z = a.chunk { }`, the `chunk` VALUE shape) but still has two later
seams: `p x.class` must answer `Enumerator` for a pinned chunk-family local,
and `l = [a.chunk_while { }, 1]; p l[0].to_a` needs the mixed-literal element
cast. `test/chunk_family_enumerator_value.rb` keeps 4 unrelated obstacles
(poly ivar, class-body statement, keyword/rest, `__enum_to_a`). That is the
next item's plan.
