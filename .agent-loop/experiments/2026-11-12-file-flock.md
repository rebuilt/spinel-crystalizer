# File#flock and Ruby's LOCK_* answers

Iteration 933 (2026-11-12). Item: `test/flock_nonblock_held` (the only
BUILDFAIL of the seven programs that mention `flock`/`LOCK_`).

## Measurements

CRuby (`ruby test/flock_nonblock_held.rb`) answers:

```
0        a.flock(File::LOCK_EX)
false    b.flock(File::LOCK_EX | File::LOCK_NB)   # held by a
false    b.flock(File::LOCK_SH | File::LOCK_NB)   # held by a
0        a.flock(File::LOCK_UN)
0        b.flock(File::LOCK_SH | File::LOCK_NB)   # a released it
0        a.flock(File::LOCK_SH | File::LOCK_NB)
false    a.flock(File::LOCK_EX | File::LOCK_NB)   # b holds SH
held     (the same call again in `unless`)
false    boxed.flock(File::LOCK_EX | File::LOCK_NB)
0        b.flock(File::LOCK_UN)
0        boxed.flock(File::LOCK_EX | File::LOCK_NB)
true     e.is_a?(SystemCallError) for flock(0)
```

`File::LOCK_SH/EX/NB/UN` are 1/2/4/8 (probed). An IO pipe's `flock` is
`NoMethodError: undefined method 'flock' for an instance of IO` (probed);
only `File` has it.

Crystal 1.21: no `File#flock(op)`; `flock_exclusive(blocking)` /
`flock_shared` / `flock_unlock` answer nil and RAISE `IO::Error` for the
nonblocking failure. `LibC.flock(fd, LibC::FlockOp.new(op))` is available and
returns the raw result; `Errno.value.message` gives strerror text. Crystal has
no `SystemCallError` class (a program-local `class SystemCallError < Exception`
compiles and answers `is_a?`), and `File::LOCK_*` do not exist.

## Hand-patched shape (byte-identical to CRuby)

`class SystemCallError < Exception; end` plus

```crystal
def sp_flock(f, op : Int) : Int32 | Bool
  unless f.is_a?(File)
    raise NoMethodError.new("undefined method 'flock' for an instance of #{sp_ruby_class_name(f)}")
  end
  r = LibC.flock(f.fd, LibC::FlockOp.new(op.to_i32))
  return 0_i32 if r == 0
  err = Errno.value
  if (op & 4) != 0 && (err == Errno::EAGAIN || err == Errno::EWOULDBLOCK)
    return false
  end
  raise SystemCallError.new(err.message)
end
```

with `File::LOCK_*` remapped to the integer bits at the constant read. The
emitted program printed exactly the CRuby output above.

## Landed

- `cr_const_remap` spells `File::LOCK_SH/EX/NB/UN` as `1/2/4/8`.
- the `flock` call arm (gated on a TY_IO / IO-constant / mixed-IO-literal
  receiver and `!cr_user_method_ok`) emits `sp_flock(recv, op)` and sets
  `uses_flock` + `uses_no_method_error`.
- the gated prelude appends Ruby's `SystemCallError` (a user class of the name
  wins) and the helper above.

The boxed receiver `boxed = [a, 0][0]` is the existing
`cr_recv_may_io_mixed` shape, so it needed no second rung.

Manifest delta is exactly `test_flock_nonblock_held`. The five `File::LOCK_`
programs were re-run through the corpus harness: the target PASS, the other
four (`boxed_file_controls`, `flock_wait_leaves_world`, `io_closed_stream`,
`io_instance_read_surface`) stay REFUSED at their earlier seams.
