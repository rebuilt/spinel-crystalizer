# 2026-11-14 — `String#bytes` answers Ruby's INTEGER array on every receiver

Item: the `## NEXT` the driver's iteration-2 handoff named — a definite
String's `.bytes` answers Ruby's INTEGER array. It is the seam the
`String#codepoints` rung exposed and the SOLE blocker of
`test/gc_str_arg_rooted`.

## The disagreement, measured

The analyzer types `String#bytes` as an integer array; the emitter spelled the
call as Crystal's `bytes`, whose element is `UInt8`. Two probes over HEAD's own
emission (`/tmp/exp/byt`, HEAD binary saved as the `before/` emissions):

1. `exp/by1.rb` — the typed-slot half, from the handoff:

   ```ruby
   keep = []
   2.times { |i| keep << "ab#{i}".bytes }
   ```

   HEAD emits `sp_store_any(__spz0, "ab#{i}".bytes())` against
   `keep : Array(Array(Int64)) = [] of Array(Int64)` →

   ```
   Error: no overload matches 'sp_store_any' with types
          Array(Array(Int64)), Array(UInt8)
   ```

   So the analyzer's own pin rejects the emitter's spelling of the same value.

2. `exp/sum1.cr` — the arithmetic half, which is the WORSE half because it is
   not a build error:

   ```crystal
   b = ("x" * 3500).bytes   # Array(UInt8)
   b.sum
   ```

   Crystal answers `Array(UInt8)` and its `sum` accumulates in the element
   type: `Unhandled exception: Arithmetic overflow (OverflowError)`.
   CRuby 4.0.9 answers `3500`. That is exactly `test/gc_str_arg_rooted`'s
   `total += b.sum` over a 3,500-byte row: HEAD cannot even build it, and a
   shorter row would have produced a silent wrong answer.

## The fix, and the two shapes it had to not break

`sp_str_bytes` already existed for the mutable `SpStr` receiver, but answered
`Array(Int32)` — also rejected by the `Array(Array(Int64))` pin, and also not
Ruby's Integer. Both arms now answer `Array(Int64)` (`.map { |x| x.to_i64 }`)
and the gate gained `srt == TY_STRING` beside the existing
`cr_value_is_spstr` / `cr_read_is_spstr` — the same shape the `codepoints` arm
uses. `cr_user_method_ok(g, name, srt, 0)` still stands, so a program's own
`bytes` keeps its dispatch.

Checked, not assumed:

- **`pack`**: the emitter replaces the whole call with `sp_pack(a, fmt)`, whose
  body is `a.map { |x| sp_box(x) }`. Crystal defines no `pack` for
  `Array(Int64)` (probed: `undefined method 'pack' for Array(Int64)`), so a
  program feeding `.bytes` into `pack` would have been a BUILDFAIL before for a
  different reason; `sp_box(Int64)` exists while the `UInt8` element needed the
  dedicated `sp_concat_any(…, Array(UInt8))` overload (its comment: a byte has
  no exact `sp_box` overload because UInt8 casts to both Int64 and Float64).
  Int64 removes that need; the UInt8 overloads stay valid, just unreached by
  this source. `test_pack_utf8` (a baselined PASS whose `.bytes` reads the
  ANSWER of `sp_pack`) re-ran PASS.
- **iteration 715's `cr_fresh_call_push_lift` arm 2**: it detects the
  `bytes`-named fresh call through the analyzer's ARRAY type and returns 2 so
  the lift spells `.map { |__spfc| sp_box(__spfc.to_i64) }`. Its detection is
  name-and-type based, not UInt8 based, so it still fires; `to_i64` on an
  `Int64` element is a no-op that compiles. `test_push_onto_fresh_typed_array`
  (`sp_push_boxed(sp_str_bytes("ab"), "z")`) re-ran PASS.

## Sizing before implementing

155 corpus programs mention `.bytes`; all 155 emitted into `before/` with the
HEAD binary (4 of them already emitted `sp_str_bytes`). After the change,
exactly **27** of the 155 re-emit differently — the manifest delta is the
regression proof, so all 27 went through `scripts/crystal_corpus.sh`:

```
26 PASS / 1 BUILDFAIL
```

Attributing against HEAD's own emission (the baseline lags HEAD by five
uncounted gains from iterations 917–918), by compiling `before/` and comparing
to live CRuby:

| program | HEAD | now |
| --- | --- | --- |
| `test_gc_str_arg_rooted` | BUILDFAIL (`Array(UInt8)` store) | **PASS** |
| `test_bundle_file_a` | PASS | PASS |
| `test_scrub_bang_in_place` | PASS | PASS |
| `test_straight_line_append_accumulator` | PASS | PASS |
| `test_string_concat_value_snapshot` | PASS | PASS |
| `test_embedded_nul_promoted_handle` | BUILDFAIL | BUILDFAIL |

So the rung is **+1 PASS** (`test_gc_str_arg_rooted`, byte-identical to live
CRuby 4.0.9 through the corpus harness), 20 baselined PASSes held, and no new
DIFF. `test_embedded_nul_promoted_handle` stays a BUILDFAIL on an unrelated,
already-parked seam: `Error: Packed is not a class, it's a annotation` (its
`class Packed`), the rename family iteration 541 measured.

## Measured dead end: `TY_STRBUF` in the gate

Adding `srt == TY_STRBUF` (analyzer kind "mutable String") beside `TY_STRING`
was implemented, built, and re-emitted over all 155: **zero programs** changed
beyond the 27 — every `TY_STRBUF` receiver is already caught by
`cr_value_is_spstr` / `cr_read_is_spstr`. A gate arm with no measured program
and a new union-receiver risk is not a change, so it was reverted; the rung
ships the `TY_STRING` form only.

## Conclusion

Land: both `sp_str_bytes` arms answer `Array(Int64)`, the gate accepts a
definite String receiver, manifest delta exactly 27 programs, 26 PASS /
1 unchanged BUILDFAIL, +1 PASS against HEAD, nothing owed in the inventory.

Left open by this item (next turn's candidates, both siblings of the same
disagreement): `String#each_byte` and `String#bytes`-via-a-union receiver (a
`String | SpStr` slot has no `sp_str_bytes` arm yet — no corpus program reaches
it, so no overload was added), plus the `## NEXT` leftovers the handoff named
(`String#lines`/`#chars` with a block beside `codepoints`, the binary-string
`b` byte/char model).
