# Hash#assoc/#rassoc on a Hash, boxed merge literals, and narrow Hash#to_proc
(iteration 730, 2026-11-05)

## Item

STATE frontier #1: "`assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`"
(the 717/718 exposure `test_polypoly_hash_assoc_to_proc`).

## Measurement

```
bin/spinel --target crystal test/polypoly_hash_assoc_to_proc.rb -S > p.cr
crystal build p.cr
=> Error: Hash(Symbol, Symbol) can't be merged into Hash(SpValue, SpValue)
```

`h = Hash.new { |hh, k| ... }` is emitted as `Hash(SpValue, SpValue).new do`,
but `h.merge!(foo: :bar)`'s argument is a `KeywordHashNode`, whose emission
ignored any boxed marking (and the merge-branch scan only considered
`HashNode`). Behind that the test needs `Hash#assoc`/`#rassoc` (Crystal has
neither) and `Hash#to_proc` (Crystal has no Proc value either; the general
Proc model is frontier item #5/#6).

## Change

- `sp_assoc_any`/`sp_rassoc_any` gained Hash overloads. A boxed hash holds
  SpValues, a concrete one raw keys, and Ruby's key comparison is `eql?`:
  `sp_assoc_eql` compares an Integer with any Crystal integer width as equal,
  a Float only with a Float (so `1.0` misses an Int-keyed hash), and falls
  through to `==` for the SpValue side (SpValue#== answers a raw operand).
  The dispatch gate now accepts a concrete hash receiver, and the poly-receiver
  gate marks that a Hash may be behind it.
- A `merge!`/`update` on a default-proc hash (`Hash.new { ... }`, emitted as
  the boxed carrier) marks a non-empty literal/keyword-hash argument with
  `cr_mark_hash_box`; `cr_mark_hash_box` and the KeywordHashNode emitter now
  honor that (box both key and value).
- Narrow `Hash#to_proc`: a local whose only write is `HASH.to_proc` and whose
  every read is `.call(k)` or a `&local` block argument is emitted as the HASH
  itself (`cr_hash_proc_local_ok`); `.call(k)` becomes
  `sp_hash_proc_call(hash, k)` (`h[sp_box(k)]?` for the boxed hash, `h[k]?`
  otherwise) and `&hash` / `&local` becomes `{ |k| sp_hash_proc_call(hash, k) }`.
  Any other use keeps the old emission (a real Proc value, still unsupported).

## Result

The 5-program manifest delta re-ran as 5 PASS with exactly three transitions:

- `test_polypoly_hash_assoc_to_proc` BUILDFAIL→**PASS**
- `test_hash_flatten_rassoc_compact` REFUSED→**PASS**
- `test_int_hash_nil_or_boxed_key` REFUSED→**PASS**

and two held PASSes (`test_typed_array_assoc_nil`,
`test_yield_receiver_builtin_more_array_hash_shared`). No PASS regressions, no
new DIFF. A first version used the shared `sp_eql` for the Hash key compare,
which missed `h.assoc(j)` because Crystal's `index` answers Int32 while the
hash key is Int64 and `sp_eql` compares the Crystal class; the local
`sp_assoc_eql` fixes it. The broader `sp_eql` class-strictness bug is left
untouched here (it would re-emit every eql? user for no measured PASS).

Gate green (manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19
diverge=2). Counts at HEAD expected: **PASS 1,629 / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 266 / REFUSED 7,230** (the driver's full run
must confirm; no subset re-baseline).
