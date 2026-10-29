# 2026-10-29 — non-UTF-8 string literals emit valid Crystal; `to_h` identity (+3 PASS)

## The bug this found

Chasing `String#scrub` (2 sole-obstacle programs) exposed an emitter bug rather
than a method gap: a Ruby literal holding a byte that is not valid UTF-8
(`"\xff"`, `"a\xffb"`) was written into the `.cr` **verbatim**, so Crystal
rejected the whole file before compiling:

```
Error: file '.../test_string_scrub.cr' is not a valid Crystal source file:
       Unexpected byte 0xff at position 46954, malformed UTF-8
```

`cr_emit_escaped` copied every byte >= 0x20 as-is (it only escaped < 0x20). The
fix validates the *whole slice* first (`cr_utf8_slice_ok`: sequence length,
continuation bytes, overlong/surrogate/out-of-range checks) and, when the slice
is not valid UTF-8, escapes every high byte as `\xNN` — which Crystal decodes
back to the same byte (`p "\xff".bytes` -> `[255]`). A valid UTF-8 slice is
copied exactly as before, so no already-emitted program changes text: the
manifest shows only the 4 programs below, no CHANGED rows.

## Landed

- the literal escape fix (above);
- `scrub` in the String allowlist — Crystal's `String#scrub` was probed against
  CRuby over invalid bytes, the replacement string, and the default U+FFFD
  (`[239, 191, 189]`), byte for byte;
- `Hash#to_h` (no block) emits the receiver: Ruby's Hash#to_h is the identity
  (a defaulted Hash keeps its default);
- `Array#prepend` translates to `unshift` (the same variadic
  prepend-and-return-self); the old refusal line is gone, and a String receiver
  still refuses.

## Measured

Subset: all 180 corpus programs mentioning `.codepoints`/`.scrub`/`.prepend`/
`.to_h`.

**+3 PASS** — `test_string_scrub` (the literal fix), `test_regexp_sub_gsub_realloc`
(same), `test_hash_to_h_identity` (the Hash arm) — 0 PASS lost, 0 new DIFF, and
one REFUSED→BUILDFAIL: `test_to_h_on_boxed_hash`, which advances to a poly
`to_h` whose `else __sp_th1.to_h` branch is a nil receiver (Ruby's
`nil.to_h` is `{}`). That poly-dispatch arm already existed; adding a `when
Nil` arm was tried and did not fix it (the program then stops on a
`Hash(String,String)#merge` union), so it was reverted rather than left as dead
code. The dead `to_h`-on-poly refusal that could never fire was removed too.

## Dropped

- `codepoints` allowlisting: exact (probed), but it only converted REFUSED→
  BUILDFAIL — the programs stop on `Array(UInt8)` vs `Array(Int64)` (`.bytes`
  element type) and on `+"x"`/String#b, so the name was not added.
- `cycle`: Crystal's cycle iterator has no `take` (the runtime reopens
  Array#take only) and Ruby's endless `cycle` is a replayable Enumerator, so
  the 2 programs need more than a name.

Expected adopted-relative: **PASS 1,071**, DIFF 70, BUILDFAIL 320, REFUSED
6,481.
