# 2026-11-02 — `Exception#detailed_message`: built, correct, REVERTED (blocked on the exception-class rung)

Iteration 515. Frontier item (2): `detailed_message` — the new first seam of
`test_exception_message_nul` after iteration 514.

## Measurement

Ruby 3.2+ `detailed_message` (no keywords) is `"<message> (<ClassName>)"`, with the
class-name fallback for a message-less exception:

    RuntimeError.new("q\0r").detailed_message   # "q\0r (RuntimeError)"  (18 bytes)
    E2.new.detailed_message                     # "E2 (E2)"
    ArgumentError.new("m").detailed_message     # "m (ArgumentError)"

Crystal has no such method.

## What was built

A gated `sp_detailed_message(e)` helper emitting exactly that text, and an arm for
a `detailed_message` read on a pure exception receiver (a program's own override
and the `highlight:` keyword form keep their own paths). Both affected programs
built — and both then DIFFed on the CLASS NAME, not on the message:

    ref: "bad state (StandardError)"     got: "bad state (Exception)"

`raise StandardError, "..."` is emitted as `Exception.new("...")` because the
backend maps Ruby's builtin exception classes onto Crystal's (`cr_exception_name`),
so the class renders as `Exception`. That is the parked **missing-exception-classes
rung** (BLOCKERS, iteration 168: measured 2 PASS / 20 DIFF / 100 BUILDFAIL), and a
new DIFF is not landable.

## Decision

Reverted. Notes: the helper itself is correct and should land TOGETHER with a
per-name exception class (a `SpNamedError < Exception` carrying the Ruby class
name, with `sp_ruby_class_name` reading it) — but that is an UNCONDITIONAL runtime
edit and needs a full loop-owned run to validate.

## Result

No source change; tree at HEAD; manifest check green (1873 emitted / 7286
refused). Counts unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL
**320**, REFUSED **7,285**.
