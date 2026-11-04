# 2026-11-03 (5) — the regexp engine crash depends on the PROGRAM, not the call site (no source change)

Third probe of the regexp-error rung (565, 566, and this turn). The new finding is
that the crash is a property of the PARSED PROGRAM, not of where or when the call
is made.

## Measurements

| call site | program | result |
|---|---|---|
| top of `main` | any | works (`premature end of char-class: /[invalid/`) |
| right after `sp_parse_file` | `/tmp/exp/bad2.rb` (a regex literal, no `Regexp.new`) | works |
| right after `sp_parse_file` | `test/regexp_error_catchable.rb` | **SEGFAULT** |
| a pre-pass in `main` just before codegen (the design that would let the emitter consult a table) | `test/regexp_error_catchable.rb` | **SEGFAULT** |
| top of `codegen_program_crystal` | any | SEGFAULT |

So the call is fine for a program without a `Regexp.new` argument and for a
program whose only regexp is a literal, and dies for the program that CALLS
`Regexp.new("[invalid")`. A valid `Regexp.new("hello")` in the same engine works
(the pre-pass ran and answered NULL).

The pre-pass design (scan `Regexp.new(<StringNode>)` after parsing, store the
engine message, let the emitter emit the raise) is therefore sound in shape but
cannot be exercised: the engine call itself dies for exactly the programs it
would serve.

## Where this leaves it

The engine's error path (`re_raise_msg` → the installed handler → longjmp) is
reached only for invalid patterns, and it is the handler path that dies — the same
handler works from `main`'s frame before parsing. The next probe should isolate
that path: call the engine on an invalid pattern with NO handler installed (it
prints and `exit(1)`s) versus with `re_lit_check`'s handler, on the same program,
to separate "the compile fails" from "the longjmp/handler is unsafe here".

Reverted; tree at HEAD; counts unchanged (**PASS 1,504 / DIFF 66 / 0 rows owed at
the adopted baseline, 4 owed at HEAD**).
