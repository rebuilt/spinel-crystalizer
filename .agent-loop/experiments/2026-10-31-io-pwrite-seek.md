# Iteration 391: IO#pwrite and IO#seek answer Ruby's values (+1 PASS)

## Hypothesis

`test/io_pwrite_binary_seek_errno.rb` fails on `undefined method 'pwrite' for
File`. Ruby's `IO#pwrite(s, off)` writes at an offset WITHOUT moving the stream
position and answers the byte count (embedded NULs are data); `IO#seek` answers
0 and raises `Errno::EINVAL` for a refused offset. Crystal has neither
`pwrite` nor that `seek` contract.

## Experiments

1. Probed Crystal: `File#pos`, `#seek`, `#pos=` exist, but `#write` answers
   **nil**, so the byte count has to come from the slice; there is no `pwrite`.
2. `sp_io_pwrite` saves `pos`, seeks, writes `s.to_s.to_slice` (all bytes,
   NULs included), restores `pos` and answers the slice size. With that the
   program builds and only the seek lines diverge: Crystal raises `IO::Error`
   ("Unable to seek (…): Invalid argument") where Ruby raises `Errno::EINVAL`,
   and Crystal's `seek` answers the stream where Ruby answers 0.
3. `sp_io_seek` answers 0 and maps a failed seek to a program-local `SpEINVAL`
   class; the class shim (`sp_class_of_exc`, emitted only for programs that read
   `e.class`) gains an `SpEINVAL` → `Errno::EINVAL` line **only when the seek
   helper is emitted**, so the other 118 programs that use the shim keep a
   byte-identical prelude (the first cut changed all of them textually and was
   narrowed to this).

## Result

`test/io_pwrite_binary_seek_errno.rb` is byte-identical to CRuby (all 36 values
and the `Errno::EINVAL` line). Manifest delta is two programs: the target
BUILDFAIL→**PASS** and `test_file_seek_tell_rewind`, which stays PASS through
the new seek helper. No regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

`IO#pwrite` and `IO#seek` follow Ruby's answers, and the EINVAL mapping is scoped
to the programs that need it.

Expected at HEAD: PASS 1,265, DIFF 66, BUILDFAIL 287, REFUSED 6,319.
