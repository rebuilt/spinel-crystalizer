# 2026-12-06 — the `b` rung: census, and why the copy is a mutable `SpStr`

Phase n297. Item: `method 'b' is not in the Crystal subset` (9 sole-obstacle
programs per the name histogram; the handoff said 6).

## Census (per-program `SPINEL_CRYSTAL_WHYS=1` logs, current binary, `bin/spinel`)

| program | the `b` expression | next obstacle after `b` |
| --- | --- | --- |
| `test_binary_string_length_bytes` | `s = +"é".b` then `.bytesize`, `s[1]`, `s.getbyte`, `<<`, `concat` | none |
| `test_bundle_file_a` | `buf = +"abc".b` | none |
| `test_encoding_inspect_binary` | `"".b.encoding` | `encoding` on a mutable String |
| `test_index_opw_local_recv_root` | `"\x01\x02\x03".b * 4` into a float histogram | `sp_getbyte_any` for `String \| SpStr` |
| `test_string_inspect_invalid_utf8` | `p "abc".b` | none |
| `test_string_range_slice_start_before_nil` | `p "abc".b[-4..]` | none |
| `test_poly_eq_immediates` | `[1].include?("x".b)` | bytes-as-characters (`include?`) |
| `test_regexp_unicode_ctype` | `"\xC3\xA9".b * 4` | union `*` + `sp_getbyte_any` |
| `test_string_codepoints_block` | `"é".b.codepoints { }` | bytes-as-codepoints |
| `test_string_split_invalid_utf8_raises` | `s.b.split(" ")` (non-ASCII `s`) | byte-vs-char split + the invalid-UTF-8 error |

So the rung reaches **six** programs; four of them need the BYTES model
(`codepoints`, `include?`/`index`, `split`, the `getbyte`-over-`*` pair) and stay
refused with the same honest reason.

## Two measurements that changed the design

1. **There is no `Integer#b` to land.** The oracle here is CRuby 4.0.9:
   `ruby -e 'p 5.b'` → `undefined method 'b' for an instance of Integer`. The
   handoff's `5.b == "101"` premise is a different Ruby's answer, so the arm
   takes a String receiver only.
2. **The copy's `frozen?` decides the representation.** Ruby's `b` copy is
   unfrozen; Crystal's `String#dup` is FROZEN (probed: `s = "abc".dup;
   p s.frozen?` → `true`), so `SpStr.new((recv).to_s)` is the spelling that
   does not answer a wrong `frozen?`. Probes `/tmp/exp/probe11/{a,b}.rb`: the
   `.to_s.dup` spelling printed `false` for `frozen?` (Ruby) / `true`
   (emitted) and Crystal's own `#<Encoding:UTF-8>` for `.encoding`; the
   `SpStr.new` spelling agrees on `frozen?`/`frozen? after <<`/`bytesize`/
   `getbyte`/`*` and leaves `encoding` refused (the existing named refusal for
   a mutable String). That also matches the house model, where `"abc".dup`
   already emits `SpStr.new("abc")` and answers `false`.

## Guards, and why each exists

`cr_str_b_spstr` (src/codegen_crystal.c, before `cr_value_is_spstr`): zero
arguments, no block, no safe-nav, `argc == 0`, a receiver that exists and is
`TY_STRING`/`TY_STRBUF`, no program method of the name for that receiver kind
(`cr_user_method_ok`), and `cr_str_bytes_all_ascii(g, recv)`. The ASCII gate is what keeps the rung honest:
a String whose bytes are all ASCII renders, indexes and prints identically
whether read as bytes or characters (and `s.bytes` for such a value answers
`Array(Int32)`, as Ruby does), while `"é".b` must read BYTES — so the four
byte-model programs keep their named refusal instead of silently emitting a
character-based answer.

Emission order matters and was checked, not assumed: `cr_emit_call_special`
(`:44780`) is called from `cr_emit_call_inner` at `:60482`, long before the
subset name gate at `:62106`, so claiming `b` there needs nothing from
`cr_builtin_ok` (`:21979`) — `dup` is claimed and absent from it. An unclaimed
`b` (non-ASCII bytes, an Integer receiver, a program's own `b`) still refuses
with the same named reason.

`cr_value_is_spstr` also learns the fact, mirroring the `encoding` arm, so the
`String#*` → `sp_str_mul` SpStr route sees `x.b * 4`. Corpus-neutral in status
(`test_index_opw_local_recv_root` is BUILDFAIL one seam later, on the missing
`sp_getbyte_any(String | SpStr)` overload), kept because the alternative — a
`*` overload whose receiver is `String` only — is the hole iteration 892 fixed
for `sp_mut_prepend`.

## Result

Manifest delta 17 programs: the six `b` targets plus eleven that emit the gated
`sp_pack` block (`test_array_pack_returns_string`,
`test_data_with_shared_string_member`, `test_embedded_nul_promoted_handle`,
`test_file_size`, `test_pack_utf8`, `test_regexp_many_character_classes`,
`test_setbyte_nul_bytes`, `test_string_search_binary`,
`test_string_splice_repeated_gc`, `test_string_with_embedded_nul`,
`test_strip_nul`). Corpus harness over exactly those 17: **14 PASS / 3 BUILDFAIL**
against 12 PASS before — 2 REFUSED→PASS
(`test_string_inspect_invalid_utf8`, `test_string_range_slice_start_before_nil`),
2 REFUSED→BUILDFAIL exposures (`test_encoding_inspect_binary` needs
`encoding` on an SpStr — its emitted error is
"this expression restricts the type of variable to String, but it has a chance
of holding another type"; `test_index_opw_local_recv_root` needs
`sp_getbyte_any` for `String | SpStr`), **0 PASS regressions, 0 new DIFF**.
Ten of the 14 PASSes are baselined pack-shape PASSes that re-emit with the
masked helper and hold (`test_embedded_nul_promoted_handle` holds its
BUILDFAIL), and two of the six `b` programs
(`test_binary_string_length_bytes`, `test_bundle_file_a`) were already emitted
and hold their PASS with the new spelling.

## Along the way: `sp_pack` masked too little

`sp_pack` was in the same file and its `'C'`/`'c'`/`'n'` arms are masked to the
directive width, and CRuby 4.0.9 masks too:

    [200, 300].pack("C*").bytes  => [200, 44]        (not 200, 300)
    [300].pack("n").bytes        => [1, 44]          (not 1, 44, 44)

so the `'C'` arm now writes `(sp_pack_nilable(v) & 0xff).to_u8` and the `'n'`
arm encodes `(sp_pack_nilable(v) & 0xffff).to_u16!`. Only those two arms were
touched: `'c'`, `'N'`, `'v'`/`'V'` and the widening signed `'s'`/`'l'`/`'q'`
routes were not measured, so they keep their current spelling (a measured
residual, not a known error). No corpus program's status moved; the eleven
pack-shape programs all held their verdict, which is what makes the change safe
to ship with this rung rather than park.
