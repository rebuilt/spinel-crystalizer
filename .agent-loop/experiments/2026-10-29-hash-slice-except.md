# `Hash#slice` / `Hash#except` translate (+2 PASS)

Date: 2026-10-29 (iteration 251)
Frontier item: a fresh survey of the REFUSAL frontier (2,097 sole-obstacle
programs) after the build-fail tail was exhausted; the raw per-name histogram
listed `slice` (7 sole-obstacle programs, of which the hash form is the cheap
one) and `except`.

## Semantics (probed against CRuby)

```ruby
h = {a: 1, b: 2, c: 3}
h.slice(:c, :a)      # {c: 3, a: 1}   -- ARGUMENT order
h.slice(:zz)         # {}             -- missing keys skipped
{a: 1, b: 2}.slice   # {}             -- no keys
h.except(:a)         # {b: 2, c: 3}   -- receiver order, key removed
h.slice(*[:b])       # {b: 2}         -- splat
{1 => "i"}.slice(1.0) # {}            -- eql?+hash lookup, not ==
{a: 1}.slice(:a, :a)  # {a: 1}        -- a repeated key lands once
```

Crystal has neither method. The emitter now lowers both to helpers
(`sp_hash_slice`, `sp_hash_except`) for a hash receiver that is not a user
method. The pick compares keys with the existing `sp_eql` (Ruby's eql?+hash), so
a Float key does not match an Integer one; slice iterates the ARGUMENT list
outside and the receiver inside (argument order, repeated keys overwrite), except
keeps the receiver's order.

## Measurement

Manifest delta is three programs, all baselined REFUSED:

```
test_hash_slice          REFUSED -> PASS
test_hash_except         REFUSED -> PASS
test_hash_simple_returns REFUSED -> BUILDFAIL   (it also calls Hash#to_hash)
```

0 PASS lost, no new DIFF.

Expected at HEAD: **PASS 1,117**, DIFF 70, BUILDFAIL 324, REFUSED 6,426.
