# Poly-receiver `first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc`

Iteration 629 (2026-11-04), M3 item: the BUILDFAIL row
`yield_receiver_builtin_more_array_hash_shared` (the `yield_receiver_builtin_*`
worksheet family).

## Hypothesis

A method whose `yield` has a Hash site beside Array sites is emitted once and
monomorphized per call site. The worksheet's calls were emitted RAW on the poly
`yield`, so the Hash instantiation hit `Hash#flatten` (no such method) and the
Array instantiations hit `Array#slice(i)`/`assoc`/`rassoc` (none exist in
Crystal). Ruby's shapes differ per kind: a Hash's `first`/`shift` answer a
`[key, value]` pair Array (shift removes it), `Hash#flatten` answers the flat
pair list, `Array#slice(i)` is the index read, and `assoc`/`rassoc` search
array elements' first/second slot.

## Commands and probes

```
bin/spinel --target crystal test/yield_receiver_builtin_more_array_hash_shared.rb -S > p.cr
crystal build --release -o p.bin p.cr
```

Before: `undefined method 'flatten' for Hash(Symbol, Int64)`. A standalone
Crystal probe of the helper set reproduced every Ruby answer (`Hash#first?` and
`Hash#shift?` return Tuples; `Array#slice(i)` needs `[]?`; `assoc`/`rassoc`
return nil for scalar elements).

## Change

A poly/unknown receiver's `first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc`
routes through gated `sp_*_any` helpers that dispatch on the concrete Crystal
kind:

```
sp_first_any(Array)  -> first?
sp_first_any(Hash)   -> [kv[0], kv[1]] or nil
sp_shift_any(Array)  -> shift?
sp_shift_any(Hash)   -> delete the first key, answer [kv[0], kv[1]]
sp_flatten_any(Array)-> flatten
sp_flatten_any(Hash) -> flatten of the [k, v] pair Arrays
sp_slice_any(Array, i) -> x[i]?
sp_slice_any(Hash, k)  -> the sub-hash of that key
sp_assoc_any / sp_rassoc_any -> the pair-search of Ruby's Array#assoc/#rassoc
```

A concrete receiver keeps its existing arm, and a program's own method of the
name still wins.

## Result

The target is byte-identical to CRuby. Manifest delta is 6 programs; the
targeted 6-program run keeps its 2 PASSes and 3 other BUILDFAILs, and moves the
target **BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,544 / DIFF 37 /
BUILDFAIL 300**.
