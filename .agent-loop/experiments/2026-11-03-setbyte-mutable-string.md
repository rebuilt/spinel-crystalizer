# 2026-11-03 — `String#setbyte` on the mutable-String model (+2 PASS)

## Why this candidate

The verbatim sole-obstacle survey at HEAD (9,159 programs, `SPINEL_CRYSTAL_WHYS=1`)
put `method 'setbyte' is not in the Crystal subset` at 10 sole-obstacle programs;
in the first-obstacle build-fail survey the whole `setbyte` family was 15 programs,
every one of them a mutable-String (`SpStr`) program. `setbyte` is already in
`cr_local_mutated_string`, so the receiver side of the model was known to the
emitter; only the translation was missing.

## Ruby semantics measured first (CRuby is the oracle)

```ruby
s = "abc"
p s.setbyte(0, 300)      # 300        -> answers the ARGUMENT, not the byte
p s.bytes                # [44, 98, 99] -> the value is masked to its low byte
p s.setbyte(1, -1)       # -1  bytes [44, 255, 99]
p s.setbyte(0, 65.9)     # 65.9 (truncated to 65 for the write)
p "abc".setbyte(3, 65)   # IndexError: index 3 out of string
p "abc".setbyte(-4, 65)  # IndexError: index -4 out of string  (the ORIGINAL index)
```

`NUL` bytes must count: `Array.new(n, 0).pack("C*")` has stored length `n`, so the
write length must be the byte SIZE, not a `strlen`.

## Experiment 1 — narrow gate (definite SpStr only)

A gated `sp_str_setbyte(s : SpStr, i : Int, v : Int) : Int64` (seek in the
`SpStr`'s `IO::Memory`, write one byte, restore the position, answer `v`) plus an
arm gated on `TY_STRBUF || cr_value_is_spstr`.

Measured over the 15-program family (`scripts/crystal_corpus.sh`): **0 PASS, 3
REFUSED→BUILDFAIL**. The three that emitted then stopped at the NEXT seam
(`Packed is not a class`, `Hash(String, Int64)#[]= given SpStr`, `SpStr#split`).
The other twelve were still refused: their receivers are `String | SpStr`
unions — an ivar read, an `attr_reader` result, `Array#pack`, or a `+` result —
so a definite-`SpStr` helper cannot take them.

## Experiment 2 — union dispatch + the reader-bound local

Two pieces, both confined to the setbyte arm:

1. a generic overload
   `sp_str_setbyte(x, i : Int, v : Int) : Int64` that writes when the runtime
   value `is_a?(SpStr)` (the same defensive shape `sp_mut_shovel`/`sp_mut_concat`
   already have — a plain Crystal String is immutable and is not what a
   Ruby-mutable slot holds);
2. `cr_local_write_is_spstr_reader` — a local whose SINGLE write in its scope is
   a call that may answer the mutable handle (`b = h.buf` over a reader of a
   mutable-string ivar), which the existing `cr_value_may_spstr` does not follow.

Measured over the same 15 programs: **2 PASS** (`test_reader_read_only_no_copy`,
`test_setbyte_handle_in_place`), 4 BUILDFAIL (the three above plus
`test_self_new_pins_its_own_class`), 9 still REFUSED. Manifest delta is exactly
six programs (`-` → a hash): the 2 PASSes and the 4 build exposures. No new DIFF.

Crystal probe of the helper (in isolation): the shared handle is visible through
an alias, `setbyte(-1, 88)` rewrites the last byte, both `IndexError` texts match
CRuby, and a NUL-prefixed buffer keeps its stored length.

## Residual (measured, not fixed)

The 9 programs still refused have a receiver that is a plain `String` in the
emitted program while Ruby's value is mutable: an `Array#pack` result, a `+`
result, a string literal, or a local with more than one write. Those are the
parked immutable-String mutability model (BLOCKERS, the 91-program `<<` family),
not a second `setbyte` seam.
