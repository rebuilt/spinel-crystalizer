# IO#sysseek, and the rest of `test/io_instance_read_surface`

Date: 2026-12-03
Item: iteration 62 -- `IO#sysseek` (`f.sysseek(2)` in
`test/io_instance_read_surface`).

## Hypothesis to test (from the handoff)

The driver measured ONE unsupported node in the program -- the `sysseek`
refusal at line 36 -- and concluded that a `sp_io_sysseek` helper would make it
PASS.

## Experiment

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/io_instance_read_surface.rb -S
# spinel: test/io_instance_read_surface.rb:36: method 'sysseek' is not available
#         on this receiver (...) (1 total outside the subset)
```

The whys pass only names constructs the emitter KNOWS it cannot spell. The
method allowlist is wider than the translation surface, so the hypothesis hid
latent build errors. Removing the `sysseek` line from a copy and emitting it:

```sh
grep -v sysseek test/io_instance_read_surface.rb > t0.rb
bin/spinel --target crystal t0.rb -S > t0.cr   # rc 0, unsupported=0
crystal build --release -o t0.bin t0.cr
# Error: undefined method 'getc' for File
```

So the program's remaining seams are `IO#getc`, `IO#readchar`, `IO#getbyte`
(Crystal 1.19 has no `getc`/`readchar`; its `read_byte` answers `UInt8?`) and
`IO#each_char` (Crystal yields a `Char`, Ruby a one-character String, so
`p cs` would render `['h', ...]`). None of these is a named refusal, i.e. the
target silently stops at `crystal build` today apart from `sysseek`.

## CRuby probe for `sysseek` (ruby 4.0.9)

```ruby
f.sysseek(2)              # 2 (whence defaults to IO::SEEK_SET)
f.sysseek(2, IO::SEEK_CUR)  # 4
f.sysseek(-1, IO::SEEK_END) # 4
f.sysseek(0, 9)           # Errno::EINVAL "Invalid argument @ rb_io_sysseek - <path>"
f.sysseek(nil)            # TypeError "no implicit conversion from nil to integer"
closed.sysseek(1)         # IOError "closed stream"
pipe.sysseek(0)           # Errno::ESPIPE "Illegal seek"
getc; sysseek(1)          # IOError "sysseek for buffered IO"
```

## What landed

`sp_io_sysseek(io, off, whence = IO::Seek::Set)` checks `closed?`, seeks and
answers `pos` (Crystal's `seek` answers the stream, not the position). The call
arm claims a definite/proven IO receiver, an Integer offset and either no
whence or one of Ruby's three `SEEK_*` constants (emitted as `IO::Seek::*` by
`cr_const_remap`). Every other shape keeps the named refusal, and its text now
says so (the NUM2OFFT coercion is not modelled). Probed byte-identical on all
five valid shapes above.

Two residuals, recorded rather than hidden: Crystal's `IO#pos` folds the read
buffer into the position instead of raising Ruby's `sysseek for buffered IO`,
and a refused offset raises Crystal's `Errno::*`, not Ruby's
`Invalid argument @ rb_io_sysseek - <path>` text. No corpus program reaches
either (`test/boxed_file_controls` reads with `read(n)` only; its next seam is
`stat`).

## Measured

The manifest delta is exactly `test_io_instance_read_surface` (REFUSED ->
emitted; 2,826 emitted). A 10-program subset (the four n245 canaries, the
target, and the five other `sysseek`/`seek`/`pos` programs) is
6 PASS / 1 BUILDFAIL / 3 REFUSED against 6 PASS / 4 REFUSED at the baseline:
the target is REFUSED -> BUILDFAIL at `getc`, no PASS regressed, no new DIFF.

## Conclusion

`sysseek` is done; the target needs the sibling IO readers. The next item is
that family, and its plan is: `sp_rb_io_getc` (binmode = one byte,
text = one validated UTF-8 character, nil at EOF), `sp_rb_io_readchar`
(EOFError "end of file reached"), `sp_rb_io_getbyte` (Integer or nil),
`sp_rb_io_byte` semantics for `readbyte`, and an `each_char` arm that yields
Strings (Crystal yields `Char`). Each must be gated on a proven IO receiver so
`String#getbyte`/`String#each_char` keep their paths, and the whole
`getc`/`readchar`/`getbyte`/`each_char` corpus surface must be re-run.
