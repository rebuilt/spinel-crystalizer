# `bytesize` on a union receiver, and the poly append operand (iteration 13 / 894)

Item: `test_string_append_boxed_integer`, baselined BUILDFAIL with

```
Error: undefined method 'bytesize' for Int64 (compile-time type is (Int64 | String))
```

at `bytes_of(s)`'s `while i < s.bytesize`, where `s` is one unannotated
parameter instantiated with a union (`bytes_of("pq")` and `bytes_of(h["a"])`
with `h = { "a" => "pq", "n" => 63 }`).

## Experiment 1 — the union arm for `bytesize`

Hypothesis: `bytesize` is simply not claimed by the union `size`/`length` arm,
so widening the name list plus a `bytesize` arm in `sp_len_any` is enough.

Command (before any change):

```sh
bin/spinel --target crystal test/string_append_boxed_integer.rb -S > /tmp/exp/np/b.cr
crystal build --release -o /tmp/exp/np/b.bin /tmp/exp/np/b.cr
```

Result: the build error above, exactly as the survey named it. The receiver is
an unannotated generic parameter, so the existing union arm's gates
(`cr_value_emitted_union`, `cr_mixed_literal_elem`, `cr_local_is_splat_param`,
`cr_value_maybe_nil`) do not fire for it — the new arm has to accept
`TY_POLY`/`TY_UNKNOWN` directly and emit the same inline `case`, answering
`__sp.bytesize` for `String`, `__sp.to_s.bytesize` for `SpStr`, and Ruby's
`NoMethodError` for every other kind (Integer#bytesize does not exist in Ruby).

## Experiment 2 — what the program answers once it builds

A `bytesize` arm alone makes the program BUILD but print the wrong answer:

```
ref: pq / pq / ? / ? / hi / z / pq!      got: 112113 / 112113 / 63 / 63 / hi / z / pq!
```

Conclusion: the second seam is issue #4425 — `out << s.getbyte(i)` appends the
Integer's CODEPOINT in Ruby, and `buf << h["n"]` appends 63's codepoint `"?"`,
but `SpStr#<<(other)` is `@io << other.to_s`, so a mutable String stringifies an
Integer. The typed call sites are already right (`t << 104` prints `hi`),
because `cr_emit_str_append_arg` wraps a `TY_INT` operand in
`sp_str_chr_of(...)`; a POLY operand (`getbyte`'s answer, the boxed hash read)
takes the unwrapped path. This is a RUNTIME choice (one poly operand widens the
whole method), so it needs a value dispatch, not a static one.

## Change

1. A new arm in `cr_emit_call`'s zero-argument length family: `bytesize` on a
   `TY_POLY`/`TY_UNKNOWN` receiver (or one of the union shapes) emits

   ```
   (case __sp_bsN = <recv>
   when String then __sp_bsN.bytesize
   when SpStr then __sp_bsN.to_s.bytesize
   else raise(SpNamedError.new("NoMethodError", "undefined method 'bytesize' for " + sp_ruby_class_name(__sp_bsN)))
   end)
   ```

2. `cr_emit_str_append_arg` claims a `TY_POLY`/`TY_UNKNOWN` operand through a
   gated `sp_str_append_any(x) : String` (String → itself, SpStr → `to_s`,
   Char → `to_s`, Int → `sp_str_chr_of(x).to_s`, every other kind → Ruby's
   `TypeError: no implicit conversion of <class> into String`, with `nil`
   spelled lowercase like CRuby). Typed operands keep their old spellings.

## Verification

- Target: `diff` of stdout against CRuby is empty (`IDENTICAL`).
- Manifest delta is exactly 4 programs:
  `test_string_append_boxed_integer` (the target, BUILDFAIL→PASS byte-identical),
  `test_ordered_string_recv_byte_face_writeback` (still its baselined
  BUILDFAIL), and the two baselined PASSes `test_poly_int_chr_encoding` and
  `test_string_prepend_boxed_arg`, which re-emit (they already used the typed
  arm) and were re-run PASS.
- `scripts/crystal_agent_gate.sh`: GATE green.
- Counts at HEAD: PASS 1,813, DIFF 31, EXITDIFF 2, BUILDFAIL 163, REFUSED 7,150.
