# 2026-11-20 — the mutable String's byte-indexed read (phase n13)

## Item

Iteration n12's third exposure, the cheapest row on the frontier:
`test_string_splice_repeated_gc` was REFUSED before n12 and is BUILDFAIL at its
HEAD with

```
Error: undefined method 'byte_slice?' for SpStr
```

at `buf.byteslice(0, CHUNK * 32)` where `buf = Array.new(N, 65).pack("C*")` is
now the shared-mutable `SpStr` buffer. `SpStr` (crystal_runtime.h:401) carries
`bytesize`, `size`, `[]`, `[]=`, the `!` mutators and `count`, but NO byte-indexed
read: the emitter's `byteslice` arm (`codegen_crystal.c:41184`, landed at
iteration 667) emits Crystal's `byte_slice?`, which only `String` has, and the
one-index form emits `sp_byteslice1(s : String, i : Int)`.

Census first — the whole `byteslice` bucket, because a rung that names one class
should be measured against every program that asks the question:

```sh
grep -ln "byteslice\|byte_slice" test/*.rb | wc -l                    # 33
# baseline statuses of those 33: 6 PASS, 1 BUILDFAIL, 26 REFUSED
for t in <the REFUSED ones>; do SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/$t.rb -S 2>&1 | head -1; done
```

Every REFUSED member names a DIFFERENT first obstacle (`[]=`, `slice!` with a
Regexp, `encoding`, `b`, `valid_encoding?`, `ascii_only?`, the `pack` format
allowlist, `sysread`), so this rung's PASS gain is exactly the one exposure — and
`test_poly_str_search_oint_beside_user_method`, the bucket's only BUILDFAIL, is
unrelated.

## Hypothesis

Ruby's `String#byteslice` answers a NEW String in every form, so the mutable
buffer does not need an identity-preserving read: taking the buffer's current
bytes and slicing the copy is Ruby's answer, and the copy is never handed back.
That makes the fix `(recv).to_s.byte_slice?(...)` / `sp_byteslice1((recv).to_s, i)`
— no new runtime code, no `SpStr` reopen, and the immutable-`String` path keeps
its exact current spelling (so its four baselined PASSes do not even re-emit).

## Probe 1 — is the copy observable?

```sh
ruby -e 'b = "ABC\u0000DEF".b; s = b.byteslice(0, 3); s << "z"; p s; p b'
# => "ABCz" / "ABC\u0000DEF"     (fresh AND mutable: no aliasing back to the receiver)
```

Ruby's answer is a fresh, mutable String. Confirmed by the emitted program too:
`s.setbyte(1, 66)` then `s.byteslice(1, 3)` prints the written byte, and
`s[3, 2] = "XY"` is visible through the next slice.

## Probe 2 — does Crystal's `byte_slice?` reproduce Ruby's `byteslice`?

`probe.rb` (CRuby 4.0.9) and `probe2.cr` (Crystal 1.19.1) walk the same 34-label
table over a 7-byte NUL-bearing String: the nine one-index shapes (0, 1, 5,
size-1, size, size+1, -1, -size, -size-1), thirteen (start, count) pairs
(clamped count, count 0, negative count, start == size, negative starts past and
inside the front) and twelve Range shapes (`a..b`, `a...b`, endless, beginless,
reversed, out-of-range both ends). Crystal's `byte_slice?` pair and Range forms
agree on EVERY row, and `sp_byteslice1`'s body reproduces the one-index rule
(`at7=nil`, `at-8=nil`, `at-1="F"`). Two residuals, both pre-existing and neither
reachable from a corpus program:

- `byteslice(1, -1)`: CRuby answers **nil**, Crystal raises
  `ArgumentError: Negative count`. That holds for the immutable-String path today
  (iteration 667's spelling), so this step neither fixes nor worsens it.
- `inspect` renders a NUL as `\u0000` where CRuby writes `\x00` — a probe
  artifact (the corpus programs compare, they do not print a NUL), already the
  subject of the `test_embedded_nul_*` rows.

## Probe 3 — the exposure, hand-patched

`buf.byte_slice?` → `buf.to_s.byte_slice?` in the emitted file: builds, and the
program is **byte-identical** to live CRuby (`completed: 2000`, the four
invariant lines all true).

## Implementation and result

`codegen_crystal.c`'s `byteslice` arm: `buf_recv = cr_spstr_mutator_recv(g, recv)`
(the handle itself or an earlier mutator's answer — the same predicate the in-place
mutators use) appends `.to_s` to the emitted receiver for both the `sp_byteslice1`
form and the `byte_slice?` form, and clears `nil_ok` around that read: Ruby raises
for a nil receiver, where `nil.to_s` would answer `""` — the trade-off iteration
881 already accepted for `sp_mut_slice`. A receiver that is not the handle keeps
the byte-for-byte old spelling.

Manifest delta 2,305 → 2,305 emitted, exactly ONE row:
`test_string_splice_repeated_gc`. That is the whole blast radius: `SpStr`
receivers are a build error today, so no baselined PASS can lose its emission.
A 40-program subset (all 33 `byteslice` programs plus n12's five) reports
9 PASS / 3 BUILDFAIL / 28 REFUSED: the target **BUILDFAIL → PASS** byte-identical
to CRuby, n12's two PASSes held, its two remaining exposures still BUILDFAIL,
and 0 PASS regressions. Gate green: agree=129 refuse=16 diverge=0, inventory
clean at 34 rows.

## Recorded for the next turns

- A negative `count` raises `ArgumentError` where Ruby answers nil (both the
  String path and the new SpStr path). A cheap guard is a gated
  `sp_mut_byteslice` that returns nil for `count < 0`; no corpus program does it.
- n12's own boundary, re-checked here: when a local IS the handle, `s + "!"`
  emits `SpStr#+`, which answers `SpStr`, but `cr_call_is_fresh_str_build`
  deliberately excludes an already-SpStr operand, so the receiving local is typed
  as an immutable String. Measured `s = "\0ab" * 1; s.setbyte(1, 66);
  t = s + "!"; t << "Z"` → a NAMED REFUSAL (`method '<<' is not available on this
  receiver`), i.e. honest, not a silent divergence; and `t = s + "!"` with `s`
  NOT mutated is a plain String and works (`SpStr.wrap(s + "!")`).
- The `.to_s` copy means a mutation through the buffer after the slice is not
  visible through the slice — which is Ruby's answer too, since the slice is a
  copy.
