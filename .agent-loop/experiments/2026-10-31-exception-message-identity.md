# 2026-10-31 — an exception's mutable message keeps its identity (1 PASS)

## Hypothesis

`test_scan_subject_exception_to_s`:

```ruby
t = +"abc"; ex = RuntimeError.new(t); s = ex.to_s
t.scan...  # grows t from the block, subject is s (the SAME String)
```

Ruby stores the message object and `Exception#to_s`/`#message` answer that same
String back, so `s` aliases `t`; growing `t` in the block makes the scan raise
`"string modified"`. At HEAD the program is BUILDFAIL on
`RuntimeError.new(t)`: Crystal's Exception takes a `String`, not an `SpStr`
(and even `t.to_s` would snapshot, losing the alias).

## Experiment / change

- Measured CRuby: `ex = RuntimeError.new(t); s = ex.to_s; t << "z"; p s`
  answers `"abcz"` — `s` is the same object, not a copy.
- The emitter takes the shape only when it can prove no escape: for the write
  `ex = Cls.new(arg)` (a BUILTIN exception class, `arg` an SpStr), every read of
  `ex` in the same scope must be a zero-argument `to_s`/`message` receiver
  (`cr_exception_local_msg_spstr` / `cr_exc_new_alias_arg`). Then the
  constructor emits `Cls.new(arg.to_s)` (the snapshot Crystal needs) and those
  reads emit the original SpStr expression, restoring the identity.
- A user exception class, a non-SpStr message, or any other use of the
  exception local (escape, another method, a non-message call) leaves the old
  path untouched, so no silent snapshot is shipped.

## Result

Manifest delta is exactly 1 program: the target BUILDFAIL→**PASS**,
byte-identical to CRuby (`[RuntimeError, "string modified"]`, `"abcz"`). No
other program's emission moved, so no baselined PASS could regress; no new DIFF.
Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,338**, BUILDFAIL 351, REFUSED 7,363. Next:
the remaining exposures (`ivar_nil_guard_reads_slot_not_hold`,
`scan_param_subject_implicit_calls`) and the survey clusters (4
`Pointer#copy_from`, 3 `undefined method 'n' for SpValue`).
