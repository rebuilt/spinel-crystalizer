# IO readers: the closed-stream check comes before the limit-0 answer

Date: 2026-12-03 (iteration 64, phase n248)

## Hypothesis

`sp_rb_io_gets`/`sp_rb_io_gets_para` answer `""` for a `limit` of 0 before
asking whether the handle is open, so `gets(0)`/`gets("", 0)` on a CLOSED
handle answers `""` where CRuby raises `IOError "closed stream"`. The
`each_line`/`readlines` helpers likewise raise `ArgumentError "invalid limit:
0"` before the stream check.

## Probe (CRuby 4.0.9)

`/tmp/exp/io-closed/probe.rb`, a file handle closed and a write-only handle,
each read with the limit-0 forms:

```
["closed gets(0)",         IOError, "closed stream"]
["closed gets",            IOError, "closed stream"]
["closed readline(0)",     IOError, "closed stream"]
["closed each_line(0)",    IOError, "closed stream"]
["closed readlines(0)",    IOError, "closed stream"]
["closed gets('',0)",      IOError, "closed stream"]
["wo gets(0)",             IOError, "not opened for reading"]
["wo gets",                IOError, "not opened for reading"]
["wo readline(0)",         IOError, "not opened for reading"]
["wo each_line(0)",        ArgumentError, "invalid limit: 0 for each_line"]
["wo readlines(0)",        ArgumentError, "invalid limit: 0 for readlines"]
["wo gets('',0)",          IOError, "not opened for reading"]
```

So the order is: closed-stream check FIRST (ahead of the limit check in every
helper), then the limit-0 `ArgumentError` for each_line/readlines, then the
readability check, then the limit-0 `""`.

## Write-only half

A narrow static scan of every `test/*.rb` for a local bound by a
`File.open`/`File.new` with a write-only mode (`"w"`, `"wb"`, `"a"`, WRONLY…)
and then used as the receiver of a reader names exactly two programs:

- `test_io_access_mode_checks` (REFUSED, 63 unrelated first obstacles),
- `test_io_set_encoding_unknown_name_reopen_mode` (a false positive: its mode
  is a parameter, and the file is opened `"rb"`).

A direct search for a read on a write-mode `File.open(...)` call result finds
only writes. No corpus program can reach the "not opened for reading" arm from
a passing position, and the backend does not model the open mode at all
(Crystal's `IO` carries none), so the arm is recorded as a named gap in
BLOCKERS rather than implemented.

## Outcome

Implemented the closed check in `sp_rb_io_gets`, `sp_rb_io_gets_para`,
`sp_rb_io_each_line` and `sp_rb_io_readlines` (closed first, then the limit
check), and extended the existing `class IOError < IO::Error` reopen to the
gets/para flags. The change is a latent-divergence fix: the corpus programs
that emit these helpers never read a closed handle and print anything from it,
so 0 status transitions are expected.
