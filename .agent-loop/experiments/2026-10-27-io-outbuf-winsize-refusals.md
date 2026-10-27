# 2026-10-27 — two IO constructs refused by name

Items: `wrong number of arguments for 'File#read'` (`test_issue_3335_frozen_io_outbuf`)
and `undefined method 'winsize' for IO::FileDescriptor`
(`test_require_io_console_winsize`), plus `test_issue_3131` which reaches the
same outbuf form.

## Measurement

`f.read(3, b)` / `f.pread(5, 0, b)` write into a caller's String; Ruby 4.0's
frozen literals make that raise `FrozenError`, and Crystal has no FrozenError
class at all (`CR_NO_CRYSTAL_EXC`). Crystal's IO exposes `read(slice)`, so the
arity is also wrong. `winsize` exists only behind io/console's ioctl.

## Change

- `cr_emit_call_special` refuses `read`/`pread` on a TY_IO receiver with two or
  more arguments, naming the outbuf/FrozenError reason.
- `cr_missing_method` refuses `winsize` on TY_IO.

## Result

- `test_issue_3335_frozen_io_outbuf`, `test_issue_3131`,
  `test_require_io_console_winsize`: BUILDFAIL → REFUSED (lines 4/4/7).
- Manifest: 3 programs move from emitted to refused; all re-run REFUSED. No PASS
  regression. Gate green.
