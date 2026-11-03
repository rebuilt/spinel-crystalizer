# 2026-11-03 (2) — the regexp-error rung: the engine check works standalone but SEGFAULTS inside the compiler (no source change)

Follow-up to `2026-11-03-regexp-error-check-segfault.md`. Two hypotheses were
tested and both disproved; the rung stays reverted.

## Hypothesis 1 — wrong length (`strlen` on a node-table slice)

`content`/`unescaped` are not C strings, so the first attempt's
`strlen(pat)` was suspect. Re-tested with the stored length
(`nt_str_len`): the call still SEGFAULTS (exit 139, before any emission).
Disproved.

## Hypothesis 2 — the engine needs a prior successful compile / init

An ISOLATED program linked against the same objects does the whole sequence
correctly:

```
$ cc -Ilib/regexp -Ibuild/csrc /tmp/exp/rl.c build/csrc/re_lit_check.o \
     build/regexp/re_compile.o build/regexp/re_exec.o build/regexp/re_utf8.o \
     build/regexp/unicase.o build/regexp/re_spinel.o -lm -o /tmp/exp/rl
$ /tmp/exp/rl
valid=(null)
invalid=premature end of char-class: /[invalid/     <- exactly CRuby's text
```

So `sp_re_literal_error` works, and works for an INVALID pattern. In the
compiler, the same call placed at the very TOP of `codegen_program_crystal`
(no emission yet, only a `fprintf` before it) still crashes:

```
$ SPINEL_CR_DBGRE=1 bin/spinel --target crystal prog.rb -S
DBGRE before
Segmentation fault (core dumped)
```

while the C target's `re_lit_index` reaches the same function successfully for
`/[invalid/` ("premature end of char-class: /[invalid/") in the same binary.
So the difference is compiler PROCESS STATE, not the call shape: something the
C codegen path does before its first engine call (or something the Crystal path
leaves behind) matters. Not identified within this turn's budget.

## Next step (cheapest unblock)

Instrument `codegen_program` (C) vs `codegen_program_crystal` for the first
successful `sp_re_literal_error` call and diff the process state it depends on
(the engine's `re_strs` TLS list and the compiler's allocation hooks are the
prime suspects) — or move the check out of the emitter entirely: a tiny
`sp_re_check_literal` helper in its own translation unit, called from `main`
before codegen, would reproduce the standalone context exactly.

No source change; tree at HEAD, gate green, counts unchanged
(**PASS 1,500 / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**).
