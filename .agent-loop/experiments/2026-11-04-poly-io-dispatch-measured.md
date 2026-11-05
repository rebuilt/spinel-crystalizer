# A poly IO receiver's write family needs a runtime kind dispatch

Iteration 646 (2026-11-04). No source change: the target was probed and the
broad type-gate attempt was reverted.

## The item

`test_poly_io_handle_methods`: an IO handle read out of a poly container
(`box[0].puts "x"`, `box[0].putc 51`, `pair[0].read`, a hash value) should
dispatch at run time.

## Measured

- The array-literal element read `box[0]` emits `IO::FileDescriptor` and
  Crystal's `puts`/`print`/`flush` work; `putc` and the Slice-taking `write`
  need helpers (Ruby's `putc` writes an Integer codepoint or a String's first
  character; Ruby's `write` takes any object and answers the byte count).
- After adding `sp_io_putc` and broadening the `read`/`write` arms to
  `TY_POLY`/`TY_UNKNOWN`, the program still fails at `s.puts` where
  `s = maybe(true)` is a maybe-nil user-method result (`IO::FileDescriptor |
  Nil`): a receiver read must assert, which needs the maybe-nil RETURN model.
- The broadened type gates REGRESSED two baselined PASSes
  (`test_share_strings_class_value_builtin_io`,
  `test_share_strings_class_value_mutating_read`): a poly receiver is not
  necessarily an IO, so routing it through an IO-only helper/build path
  misroutes other kinds.

## Conclusion

The durable form is the boxed/runtime-kind dispatch (the poly arm must test
`is_a?(IO)` at run time, not the static type gate), together with the maybe-nil
return model for the nullable slot. The attempted broad type gates were
reverted; the tree is at HEAD.
