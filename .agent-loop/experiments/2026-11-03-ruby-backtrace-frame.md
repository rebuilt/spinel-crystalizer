# 2026-11-03 (16) — a top-level raise carries Ruby's backtrace frame (+1 DIFF→PASS)

## The row

`test_exception_backtrace_empty` (issue #895) printed Crystal's own call stack
where CRuby prints one frame:

```
CRuby: ["test/exception_backtrace_empty.rb:6:in '<main>'"]
ours:  ["…/test_exception_backtrace_empty.cr:1699:1 in 'main'", … 5 more …]
```

Crystal has no `Exception#set_backtrace` (probed), so the frame has to be carried
by the emitter.

## Measurement / design

Crystal 1.21's `Exception#backtrace : Array(String)` is backed by the call stack;
reopening the class with a `sp_bt` property and a `backtrace` that calls
`previous_def` when it is unset keeps Crystal's answer for every exception
without one. The emitter knows a raise node's Ruby file (`nt_file_path` on
`node_file`, falling back to `nt->source_file`) and line (`node_line`), and the
corpus runs both the oracle and the emitter with the same relative path, so the
frame text matches byte for byte.

## Change

1. A pre-pass marks `uses_rb_backtrace` when the program names `backtrace`/
   `backtrace?` anywhere; nothing is emitted otherwise.
2. When set, the prelude reopens `Exception` (property + `backtrace`).
3. The `raise Cls, msg` arm appends
   `.tap { |__spbt| __spbt.sp_bt = ["<file>:<line>:in '<main>'"] }` when the raise
   is in the TOP-LEVEL scope. A raise inside a method keeps Crystal's stack: its
   Ruby frame list has the callers behind it, which the emitter does not model,
   so no partial list is invented.

## Result

`test_exception_backtrace_empty` is byte-identical to CRuby. Manifest delta is
three programs; all re-run: the target **DIFF→PASS**,
`test_exception_backtrace_wired` keeps its PASS (it only asks the class of the
array), and `test_poly_set_backtrace` stays BUILDFAIL (`set_backtrace` remains
refused). 0 regressions.

Counts at HEAD: PASS **1,517** expected, DIFF 57, BUILDFAIL 308. Owed at the next
adoption: REMOVE the `test_exception_backtrace_empty` row and ADD the
`test_nil_narrowing_flag_window` row carried over from 584.
