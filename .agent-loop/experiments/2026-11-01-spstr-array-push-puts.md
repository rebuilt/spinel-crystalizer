# 2026-11-01 — a String pushed into an Array(SpStr), and puts' newline rule (1 PASS)

## Item

`test_issue_3298` (after iteration 428's `Array(SpStr)` ivar declaration):
`@cookies = [+""]` declares `Array(SpStr)`, but `@cookies.push(line)` (line is a
plain String) failed (`Array(SpStr)#push String`). Once that built, the output
had an extra blank line: `puts head` on an SpStr appends a newline even when the
content already ends with `\n`, while Ruby's puts does not.

## Changes

- A push (`<<`/`push`/`unshift`) of a plain String/StrBuf into a receiver whose
  emitted type is `Array(SpStr)` (a tracked local, or an ivar whose declaration
  `cr_ivar_spstr_array` spells Array(SpStr)) wraps the argument in
  `SpStr.wrap(...)`. Ruby has one String type; the array holds the mutable
  representation.
- `puts` with one definite SpStr argument emits `puts((arg).to_s)`, selecting
  Crystal's String overload, which — like Ruby — adds the trailing newline only
  when the content does not already end with one.

## Result

Manifest delta is 10 programs: `test_issue_3298` BUILDFAIL→**PASS**,
byte-identical to CRuby on all five lines; the eight baselined PASSes in the set
hold; `test_string_append_boxed_integer` keeps BUILDFAIL. No PASS regression; no
new DIFF. Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,376**, BUILDFAIL 329, REFUSED 7,347.
