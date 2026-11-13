# 2026-11-13 — `IO#readbyte` on a poly/IO receiver

Target: `test/poly_readbyte_nilable_int_io_arm` (BUILDFAIL at HEAD).

## Hypothesis

Two independent pieces, both already sized by hand-patching the emitted `.cr`
(iteration 24's notes):

1. `class Bytes` collides with Crystal's `Bytes` alias (`Slice(UInt8)`), so the
   declaration must be emitted under the stdlib-collision spelling (`Sp_Bytes`)
   via `cr_sp_renamed_leaf`.
2. `io.readbyte` on `IO::FileDescriptor | Sp_Bytes` has no single Crystal method
   (IO spells it `read_byte`, which answers nil at EOF where Ruby raises
   EOFError; the program class owns `readbyte`), so the call needs a run-time
   `case`.

## Experiment

Probe `/tmp/exp/readbyte2/t.cr` (the helper alone, both a union instantiation
and a definite-IO one):

```crystal
def sp_readbyte_any(x)
  case x
  when IO
    x.read_byte || raise IO::EOFError.new("end of file reached")
  else
    x.readbyte
  end
end
```

- union instantiation `[Sp_Bytes.new(1), r, r].each { |x| p sp_readbyte_any(x) }`
  prints `120 / 65 / 66`, then the nil-answering class prints `nil` — exactly
  CRuby's four lines;
- a definite-IO instantiation compiles too (the `else` arm is unreachable and
  Crystal types it as NoReturn, which it accepts).

Emitter probe: with both pieces emitted, `crystal build` succeeds and
`./prog2.bin` is byte-identical to `ruby prog.rb` (`120 65 66 nil`).

## Conclusion

Land both. The gate `(srt == TY_IO || TY_POLY || TY_UNKNOWN) &&
!cr_user_method_ok(...)` keeps a definite user-object receiver's own `readbyte`
and an Object-level `readbyte` on the plain path.

Regression surface: the 8 corpus programs that mention `readbyte`/`read_byte`
are 1 PASS + 7 REFUSED for unrelated first obstacles; only the target changed.
The `Bytes` rename touches only programs that declare a class of exactly that
leaf — `cfgrep -l 'class Bytes'` finds only the target (`BytesProbe` is a
different leaf).
