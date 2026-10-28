# 2026-10-28 — Ruby's numbered backreferences `\k<1>` / `\k<-1>`

## Item

Two M3 BUILDFAILs whose first error was Crystal's regex compiler rejecting a
valid Ruby pattern:

```
invalid regex: subpattern name must start with a non-digit at 6
invalid regex: subpattern name expected at 6
```

`test_regexp_backref_ignorecase` (`/(a)\k<1>/i` on `"aA"`) and
`test_regexp_named_backref` (`/(.)\k<-1>/`).

## Cause and fix

Ruby's `\k<...>` accepts three forms: a **name** (`\k<n>`), an **absolute
group number** (`\k<1>`), and a **relative group number** (`\k<-1>`). PCRE2 —
which backs Crystal's regex — reads `\k<...>` as a *named* reference only, so a
digit (or `-`) there is a syntax error. PCRE2's spellings for the numeric forms
are `\1` and `\g{-1}`, so the literal rewriter (`cr_emit_regex_pat`, which
already translates Ruby's `\h`/`\H`) now translates:

| Ruby | PCRE2 |
|---|---|
| `\k<1>` | `\1` |
| `\k<-1>` | `\g{-1}` |
| `\k<name>` | `\k<name>` (unchanged) |

The rewrite is inside a regex literal only, and it cannot affect a pattern that
compiles today: a numeric `\k<...>` never compiled.

## Measured

Both programs **PASS** (`/(a)\k<1>/i` matches `"aA"` at 0; `/(.)\k<-1>/` does
not match `"aa"`; the named forms still work).

Over the 320-program BUILDFAIL list: **6 PASS / 0 DIFF / 6 REFUSED / 308
BUILDFAIL**. No baselined-PASS program contains `\k<` at all, so no PASS can
regress from the rewrite. Manifest diff: exactly the **2** programs above.

Expected adopted-relative counts: **PASS 1,018**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536.
