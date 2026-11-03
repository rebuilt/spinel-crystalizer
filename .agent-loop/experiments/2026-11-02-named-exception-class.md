# 2026-11-02 — `SpNamedError`: a raised builtin keeps its RUBY class name (+2 PASS)

Iteration 519. Frontier item (2): the per-name exception class parked at
iteration 515.

## The problem

The backend maps Ruby's builtin exception classes onto Crystal's
(`cr_exception_name`: `StandardError` → `Exception`, `ZeroDivisionError` →
`DivisionByZeroError`), so `raise StandardError, "bad state"` produced an object
whose CLASS renders `Exception` — `e.class`, `detailed_message` and the
message-less fallback all answered Crystal's name where Ruby answers
`StandardError`. That blocked `detailed_message` (iteration 515) and the
`e.class` lines of `test_exception_message_nul`.

## Change (all GATED — no unconditional runtime edit)

- A pre-pass (`cr_scan_named_errors`) finds a `raise <builtin>` whose Crystal
  spelling differs and sets `uses_named_error` BEFORE emission (a method body may
  be emitted before the raise).
- Such a raise emits `SpNamedError.new("<Ruby name>", <msg>.to_s)`; a bare
  `raise <builtin>` passes the Ruby name as the message (Ruby's answer; Crystal's
  own default for ArgumentError is "Argument error"), while a USER class keeps
  `Cls.new` — `raise E` calls its own `initialize` with no arguments (measured:
  passing the name there regressed `test_exception_super_message`).
- `sp_exc_name(e)` (SpNamedError's `rname`, else `sp_ruby_class_name`),
  `sp_class_of_exc` reads the same name first, and the `message`/`to_s` fallback
  + `sp_detailed_message` use it. The message fallback now tests `nil?` only — an
  EXPLICIT empty message stays `""` (Ruby's distinction; the old `empty?` test
  turned `raise ArgumentError, ""` into "ArgumentError").
- `Exception#==`/`#!=` on two exception receivers goes through `sp_exc_eq`
  (Ruby compares class and message; Crystal's `==` is identity) — measured on
  `RuntimeError.new("q\0r") == RuntimeError.new("q\0r")`.

## Result

`test_exception_detailed_message` (BUILDFAIL→**PASS**) and
`test_exception_message_nul` (BUILDFAIL→**PASS**). Manifest delta is 100 programs;
the whole set was re-run through the corpus harness: 75 PASS / 7 DIFF / 18
BUILDFAIL with exactly the two gains and **no PASS regression, no new DIFF** (one
intermediate cut regressed `test_exception_super_message`; the user-class rule
above fixed it).

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those 100 rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,466**, DIFF **88**, BUILDFAIL **317**, REFUSED
**7,286**.
