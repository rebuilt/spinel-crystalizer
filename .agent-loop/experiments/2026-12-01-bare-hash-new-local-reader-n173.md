# n173 (landed) — the bare `Hash.new` local's size read

Item: the n172 exposure `test_hash_new_default_empty` (the read-only
`Hash.new(default)` local that turn was assigned turned out to be blocked by a
mixed-width arithmetic seam; see
`2026-12-01-hash-new-default-read-only-local-n173.md`). This is the "next item
from the frontier" that turn's measurement named.

## Symptom

`test/hash_new_default_empty.rb` refused at HEAD. After n172 it EMITS and fails
to build:

```
e = Hash(SpValue, SpValue).new
puts(sp_unbox_i(sp_send_any(e, "size")))
```

`e = Hash.new` (no argument, no block) has no concrete analyzer type, so the
value-position arm spells the boxed carrier `Hash(SpValue, SpValue)` — a REAL
Crystal Hash — while the analyzer's POLY type made the later `e.size` read a
dynamic `sp_send_any(e, ...)`, whose only overloads take an `SpValue`.
`sp_send_any` also has no Hash arm, so even a boxed spelling would raise Ruby's
wrong NoMethodError at run time.

## Change

`cr_local_bare_hash_new(g, read)`: the read is a local whose SINGLE write (in
its own scope, through `cr_local_single_write_value`) is a bare `Hash.new` whose
call type is not concretely mappable (the same test the emitter's
`Hash(SpValue, SpValue).new` arm makes). A `size`/`length` read of such a local
is emitted as the native `.size()` instead of the boxed seam — Crystal's Hash
counts entries, the SpValue values do not affect it, and Ruby's `Hash#length`
IS `size` (Crystal has no `Hash#length`, so both names spell `.size()`). Gated
off a program method of the name (`cr_user_method_ok`).

## Measurement

- `test_hash_new_default_empty` REFUSED → **PASS**, byte-identical to CRuby
  4.0.9 (9/9 lines), and it BUILDS.
- Manifest delta is exactly that one program (2,561 emitted / 6,598 refused of
  9,159) — the arm changes no other emission.
- The 153-program `Hash.new` family re-ran: the only NEW move is that program
  (the other four REFUSED→PASS / REFUSED→BUILDFAIL moves are iteration 29's,
  which landed after the adopted run `20261201-072754`).
- Ledger gains `bare_hash_new_local_reader` (AGREE).

## Residual

`e.inspect`/`e.keys`/`e.to_h` on the same local still go through
`sp_send_any` (no Hash arm) — the same arm can be extended when a corpus
program needs it; nothing here asks. The blocked read-only default local and
the mixed Int32/Int64 arithmetic family are in BLOCKERS.
