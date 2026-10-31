# Iteration 388: IO#putc on a container-held stream probed (reverted)

## Hypothesis

`test/poly_io_handle_methods.rb` fails on `box[0].putc 51`
(`undefined method 'putc' for IO::FileDescriptor`). Crystal's IO has `print` and
`puts` but no `putc`, so a mapping to `sp_io_putc(io, x)` — an Integer's low byte
or a String's first character, answering the argument — should build and print
Ruby's "3".

## Experiment

1. The arm was added with the same receiver test as the other IO helpers
   (`srt == TY_IO || cr_recv_is_io_const(recv)`), plus an extension of
   `cr_recv_is_io_const` to follow a constant-index read of a fresh array literal
   of IO constants (`[$stdout, $stderr][0]`) and, later, a local bound to one
   (`box = [$stdout, $stderr]; box[0]`).
2. A debug print showed the arm IS reached with `kind=poly` and
   `io=0` — the receiver predicate never answers true. `box = [$stdout,
   $stderr]` is resolved by the analyzer to a poly array whose element read is
   `poly`, and neither the literal-follow nor the element-type check
   (`comp_ntype(elid) == TY_IO`) matched, so the arm fell through and the plain
   `.putc(...)` was emitted.
3. `print`/`puts` on the same receiver work only because CRYSTAL's IO has them
   natively — they are not evidence that the poly receiver is typed as IO.

## Result

Reverted; no source change. The program stays BUILDFAIL. The seam is the poly
container element's emitted type (a `[$stdout, $stderr]` element read is
poly even though Crystal infers `IO::FileDescriptor+`), i.e. the same
"emitted-union tracking" gap BLOCKERS records for `sub`/`split`.

## Conclusion

IO#putc needs the poly container element's emitted type (or an unconditional IO
dispatch arm), not a receiver-kind test. Counts hold: PASS 1,263, DIFF 66,
BUILDFAIL 289, REFUSED 6,319.
