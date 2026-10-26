# 2026-10-26 — a multi-line conditional as a return/next/break value

- Date: 2026-10-26 (driver iteration 10 / loop 51)
- Item: `test_gc_roots_beyond_array`, whose build error is `expecting token 'EOF',
  not 'end'`.
- Hypothesis: the unbalanced `end` is not a block-tracking bug (the block chain
  balances); it is Crystal re-parsing `return <if-expression>` as the modifier
  form `return if cond`, which swallows the `else` and leaves one `end` too many.

## Probe

```
bin/spinel --target crystal test/gc_roots_beyond_array.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
```

The def contained, from `return junk.size > 0 ? s : nil`:

```crystal
    return if junk.size() > 0_i64
  s
else
  nil
end
```

`return if …` is Ruby/Crystal modifier syntax; the following `else` cannot belong
to it, so the parser consumes the branches differently and reports the *last*
`end` as unexpected. The nested `[x].tap { … each() do … end }` closers were
counted and are balanced, so they are not the cause.

## Change

`cr_emit_ctl_value` wraps an if/unless/case value in parentheses:

```crystal
    return (if junk.size() > 0_i64
  s
else
  nil
end)
```

Ruby's ternary is an `IfNode` in Prism, so `return a ? b : c` takes this path too.
`next`/`break` share the emitter.

## Result

```
test_gc_roots_beyond_array  BUILDFAIL -> DIFF
```

The emitted program now builds and runs, and its stdout is **byte-identical to
the pinned `test/gc_roots_beyond_array.rb.expected`** (`aabue`, `aeugu`, `aeugu`).
The corpus DIFF is the oracle, not the translation: live CRuby 4.0.6 hits
`SystemStackError: stack level too deep` at the depth-7000 case and prints only
the first line (exit 1). `RUBY_THREAD_VM_STACK_SIZE`/`RUBY_THREAD_MACHINE_STACK_SIZE`
do not raise the main thread's limit, so the harness cannot reproduce the oracle
the `.expected` was pinned to. Disposition: **environmental (oracle stack limit)**.

The emission manifest changed for exactly this program, so no baselined PASS can
move. M3: 379 → 378 expected.

## Bookkeeping caveat

The DIFF inventory is validated against `test/crystal_corpus_baseline.txt`, where
this program is still `BUILDFAIL`; a row added now would be reported stale. The
row (`test_gc_roots_beyond_array  oracle-drift  environmental`) must be added in
the commit that adopts the next full-corpus run — that is the first moment the
baseline itself says `DIFF`. Recorded in `STATE.md` as pending re-baseline work.
