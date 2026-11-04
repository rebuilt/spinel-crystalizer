# 2026-11-03 (9) — a setter assignment in value position answers its argument even when the argument is a call (1 DIFF→PASS)

## Triage of the queued item (regexp unknown-escape table)

The frontier named `test_regexp_unsupported_escapes` next. Measured before
starting, and it is NOT closeable by a translation table this turn: CRuby's
`Regexp#=~` on a pattern containing `\K` answers the start of the matching
ATTEMPT (`Regexp.new("a\\Kb") =~ "ab"` is 0), while Crystal's `=~` answers the
post-`\K` match start (1). The pattern itself is byte-identical, so no dialect
rewrite can move that line, and the program keeps a DIFF until `\K`'s `=~`
position model exists (the same rung `test_regexp_keep.rb` is parked on, and it
is REFUSED). The other seven lines of that program are each translatable
(`\X` and `\p{...}` are PCRE2 features Spinel's engine merely lacks; bare
`\p`/`\g`/`\pL` and in-class `\R`/`\K`/`\X` are Ruby literals), so the rung is
worth one later turn ONLY together with the `\K` `=~` model.

## The landed item: `test_setter_value_oint_temp_per_call` (setter-value family)

CRuby answers the assigned value for `o.x = v` whatever the writer returns;
Crystal answers the writer's return value (`nil` when the writer ends in
`puts`). The emitter already wrapped the assignment form, but only when the
argument was a side-effect-free read, because it re-emits the argument as the
value. Here the argument is a call (`bus.lines = maybe(n)`) and a comparison
(`bus.flag = x > 1000`), so the wrapper skipped and the program printed `nil`
for both.

Change: when the assignment form is in VALUE position, the argument is not a
pure read and the receiver IS a pure read, emit
`(<arg>).tap { |__spset| <recv>.x=(__spset) }`. `tap` evaluates the argument
once and answers it, so side effects run once; the receiver is read after the
argument instead of before, which the purity gate makes unobservable. Statement
position keeps the plain call (it needs no value).

## Result

`test_setter_value_oint_temp_per_call` is byte-identical to CRuby. Manifest
delta is 7 programs; all were re-run through the corpus harness: four held
PASSes stay PASS, the target goes **DIFF→PASS**, and the two BUILDFAILs
(`test_setter_value_poly_root`, `test_share_stub_raise_target_handle`) stay
BUILDFAIL. 0 regressions. Counts at HEAD: PASS **1,510** expected, DIFF 60,
10 rows owed.
