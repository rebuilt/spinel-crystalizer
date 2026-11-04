# 2026-11-03 (6) — `Regexp.new("<literal>")` raises CRuby's RegexpError (3 DIFF→PASS)

Fourth probe of the regexp-error rung (565, 566, 572). The earlier
"program-dependent compiler SEGFAULT" was a **NULL field read**, not engine
state: `nt_str(..., "unescaped")` is a `RegularExpressionNode` field, and on a
`StringNode` it answers NULL, so the probe's `strlen(NULL)` crashed. The engine
call itself is fine anywhere in the emitter.

## Measurement

Diagnostic (temporary `fprintf` in the `Regexp.new` arm): for
`test/regexp_error_catchable.rb` and `test/regex_posix_class.rb` the argument is
`NK_StringNode` with `content` = `[invalid` / `[[:bogus:]]`; `unescaped` is NULL.

```
[DBG-ARM kind=142 pat=(null) pat2=[invalid]
[DBG-ARM kind=142 pat=(null) pat2=[[:bogus:]]]
```

With `content` + `nt_str_len`, `sp_re_literal_error()` answers CRuby's exact text
(`premature end of char-class: /[invalid/`, `invalid POSIX bracket type:
/[[:bogus:]]/`) from the emitter — no crash, no special frame needed.

## Change

In the `Regexp.new`/`Regexp.compile` one-argument arm, when the argument is a
`StringNode`, ask the engine before emitting. On an error, emit
`raise(SpNamedError.new("RegexpError", "<engine text>"))` and set
`uses_named_error` (the existing carrier that makes `e.class` render the Ruby
name and `e.message`/`to_s` the text). Valid patterns keep `Regex.new(...)`.

## Corpus delta

Scan of every corpus program containing `Regexp.new`/`Regexp.compile` (61, of
which 51 pass a literal): exactly **6** change emission. All 6 were baselined
DIFF, so no PASS can regress:

| program | before | after |
|---|---|---|
| `test_regexp_error_catchable` | DIFF | **PASS** |
| `test_regex_posix_class` | DIFF | **PASS** |
| `test_regexp_empty_group_quantified` | DIFF | **PASS** (its last two lines were `e.class` for `Regexp.new("*a")` / `Regexp.new("(?#c)*")`) |
| `test_regexp_class_open_bracket` | DIFF | DIFF (engine accepts `(?(...)`/collating shapes CRuby does; unchanged reason) |
| `test_regexp_control_escape` | DIFF | DIFF (engine rejects `\cA` spellings CRuby accepts) |
| `test_regexp_unsupported_escapes` | DIFF | DIFF (engine rejects `\X`) |

Both targets and `test_regexp_empty_group_quantified` are byte-identical to
CRuby. The three held rows stay DIFF: in each, Spinel's engine verdict differs
from CRuby's for some OTHER construct in the same program, which is a pre-existing
engine-compatibility gap (the same verdict the C backend's literal check uses),
not a regression from this change.

## Conclusion

LANDED. The rung's unblock was never engine state; it was the node field. The
three remaining rows need engine (not emitter) compatibility for `\X`, `\cA`
spellings and `(?(...)`-adjacent bracket forms.
