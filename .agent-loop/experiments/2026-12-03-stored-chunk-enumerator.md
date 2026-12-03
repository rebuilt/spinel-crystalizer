# A stored `chunk` Enumerator and a mixed-literal element read

Date: 2026-12-03
Iteration: 49 of the 2026-12-03 run (phase n234)
Test: `test/unknown_typed_enum_value.rb` (REFUSED -> PASS)

## Hypothesis

`test/unknown_typed_enum_value.rb` stops on one emission obstacle, line 17
`z = a.chunk { |v| v > 2 }`: the emitter claims `chunk` only inside the gated
`.to_a` arm, so a bare `chunk` in value position falls through the allowlist
gate ("method 'chunk' is not in the Crystal subset"). The rest of the file's
chunk-family values already emit (the n233 pin covers size reads; without a
size read the lazy Crystal iterator's own `to_a` is Ruby's answer).

Then measured: `l = [a.chunk_while { |i, j| j > i }, 1]; p l[0].class;
p l[0].to_a` emits but does not build, because the read's Crystal type is the
literal's element union `Int64 | Iterator::ChunkWhileIterator(...)`, where
`Int64` has no `to_a`.

## Commands and results

    bin/spinel --target crystal test/unknown_typed_enum_value.rb -S
    # before: unsupported=1, line 17 `method 'chunk' is not in the Crystal subset`

A partial program (the file minus the two `l` lines) already emitted, built and
matched CRuby byte for byte, confirming the bare `chunk` is the only refusal.

After adding (a) a bare block-bearing `chunk` arm emitting the existing
`sp_chunk(recv) { }` helper, and (b) a `cr_chunk_family_call(g, id, 1)` term in
the allowlist gate:

    crystal build  # fails only at `l[0_i64].to_a()`: undefined method 'to_a'
                   # for the union member Int64

Probe of the runtime dispatch (`/tmp/exp/e49/rt.cr`):

    def f(x : Iterator(T)) : Array(T) forall T; x.to_a; end
    def f(x) : NoReturn; sp_nm(x); end
    l = [a.chunk_while { |i, j| j > i }, 1]
    p f(l[0]?)  # => [[1.0, 2.0, 4.0]]   (Crystal's Iterator#to_a is Ruby's runs)

Conclusion: the union needs a per-kind `to_a`, not a cast. A generic fallback
calls the existing `sp_nomethod_union`, so a non-iterable receiver raises Ruby's
`NoMethodError` rather than failing to build.

## What landed

- `cr_emit_call_inner`: a bare block-bearing `chunk` on a typed Array (gated by
  `cr_chunk_family_call(g, id, 1)`) emits `sp_chunk(recv) { }`, the same
  materialization the existing `.to_a` arm uses. The allowlist gate gained the
  same predicate, so every other `chunk` shape still refuses by name.
- `cr_index_read_chunk_elem`: recognises a constant-index read of a mixed
  literal (the local's single write is the literal, no direct mutator) whose
  SELECTED element is a chunk-family block call.
- `.to_a` on that read emits `sp_enum_to_a_any(recv)` (new
  `uses_enum_to_a_any`): an `Iterator(T)` overload answers strip runs, the
  fallback raises Ruby's `NoMethodError` through `sp_nomethod_union`.

`p l[0].class` needed no fold: the runtime name shim already maps Crystal's
Iterator class to "Enumerator" (`sp_ruby_class_name`'s `n.includes?("Iterator")`).

## Result

`test/unknown_typed_enum_value.rb` is byte-identical to CRuby
(Enumerator / runs / false-true chunk pairs / `[]` / 0 / 0.5 / 4.0).

Emission manifest delta: EXACTLY that one program (2,731 emitted of 9,159).
Targeted 38-program chunk-family subset: 19 PASS, 2 BUILDFAIL, 17 REFUSED; the
only status move is the target REFUSED->PASS (`chunk_family_size_nil` also reads
PASS because it is n233's gain, after the adopted 20261203-123245 run).

## Residual

Measured and parked: `test/chunk_family_enumerator_value.rb` still needs
`Enumerator#inspect` (the Generator wrapper text with its address), which is its
own rung; nothing in this slice changes its emission.
