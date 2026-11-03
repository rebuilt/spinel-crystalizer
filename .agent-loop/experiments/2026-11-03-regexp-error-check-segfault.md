# 2026-11-03 — RegexpError from a literal `Regexp.new` pattern: attempted, compiler SEGFAULTS (no source change)

## Item

`test_regexp_error_catchable` and `test_regex_posix_class` differ because both
call `Regexp.new("<invalid literal>")`:

```
CRuby:   RegexpError: premature end of char-class: /[invalid/
emitted: ArgumentError: missing terminating ] for character class at 8
CRuby:   RegexpError: invalid POSIX bracket type: /[[:bogus:]]/
emitted: ArgumentError: unknown POSIX class name at 3
```

The pattern is a compile-time constant, so the plan was: ask the repo's own
engine (`sp_re_literal_error`, the onigmo-derived checker the C backend links)
what CRuby would say, and emit a gated `class RegexpError < Exception` plus
`(raise RegexpError.new("<engine text>"))` at that call site.

## Measured

The arm fires (`Regexp.new` with a StringNode argument, `content` holding the
pattern — Prism omits `unescaped` when the literal has no escapes), and
`sp_re_literal_error(pat, strlen(pat), 0)` **SEGFAULTS the compiler** (exit 139,
no output). The C backend calls the same function from `re_lit_index`
(`src/codegen_util.c:1827`), so the engine is reachable from the C emitter's
path but not from the Crystal backend's: the crash is inside the call, before any
emission, and reproduces on both test programs.

## Conclusion

Reverted (the tree is at HEAD). The cheapest unblock is to find what the C
emitter path initialises before `re_lit_index` (the engine's error-handler /
table state) and do the same in the Crystal backend, or to expose a small
`sp_re_check_literal` helper that performs the init itself. Until then the two
programs keep Crystal's `ArgumentError` text, which is an honest divergence
recorded in the DIFF inventory (`regexp` family).
