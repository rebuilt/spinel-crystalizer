# Time#strftime against Crystal's `Time#to_s(format)`, and Time#inspect

Date: 2026-10-29 (iteration 233)
Frontier item: the refusal bucket "method 'strftime' is not available on this
receiver (Crystal formats Time with to_s(format), whose directive set differs)"
— 9 programs list it, 8 as their only obstacle.

## Hypothesis

Crystal's `Time#to_s(format)` implements most of CRuby's strftime directive
language, and the rest can be gated at emit time: rewrite a literal format when
every directive in it was probe-verified identical, refuse otherwise. That keeps
the one-PASS-per-rung pattern without shipping a directive that prints
differently.

## Experiment 1 — the directive matrix (no spinel involved)

`/tmp/exp/strftime/probe.rb` prints a fixed instant (`Time.at(1700000000,
123456789, :nsec)`) through ~50 directives; `probe.cr` does the same with
`Time#to_s`. `probe2.rb`/`probe2.cr` move to a +09:00 fixed-offset instant, a
single-digit day and a zero-nanosecond instant; `flag.rb`/`flag.cr` sweep the
flags (`-`, `_`, `0`, `^`, `#`), widths and precisions.

Result (diff of the two outputs):

- identical: `%Y %y %C %m %B %b %h %d %e %j %H %k %I %l %M %S %L %N %z %a %A
  %s %u %w %G %g %V %D %F %T %R %r %n %t %x %X %c`, and `%:z`/`%::z`.
- Crystal inverts `%p`/`%P` (its `%p` is lowercase).
- Crystal has no `%U %W %v %Q %+ %:::z` (it prints the directive back).
- flags: only `%-m`, `%-d`, `%^B %^b %^a %^A` work (`%-y`, `%_m`, `%0d`,
  `%^c`, `%#p`, `%10Y` all print back literally).
- widths: only `%3N %6N %9N` (`%1N %4N %12N` print back).
- `%Z` agrees for UTC but differs on a fixed-offset Time (CRuby `""`, Crystal
  `+09:00`), so it stays refused.

Conclusion: a literal format can be rewritten exactly; the set above is the
verified one.

## Experiment 2 — end-to-end probe, and the bug it caught

`/tmp/exp/strftime/prog2.rb` runs 10 format lines plus `inspect` on two UTC
instants. Emitted with `bin/spinel --target crystal`, built with
`crystal build --release`, compared with `TZ=UTC ruby`.

First run: `%^B`, `%^a`, `%-d`, `%-m`, `%3N` came out as `^B`, `^a`, `-d`, `-m`,
`3N` — the rewriter copied from the flag character instead of the `%` (off by
one in the `buf_putn` start). The corpus sample did not catch it because the one
PASS it produced uses only `%z`/`%s`. After the fix the probe is byte-identical.

That is the whole reason the probe exists: a directive gate that drops the `%`
is still "supported" by the emitter and only the matrix compares it against
CRuby.

## Experiment 3 — the corpus family

206 programs mention `Time`. Statuses at HEAD vs the adopted run
`.agent-loop/corpus/20261029-064815`:

```
test_bundle_misc_c_34              REFUSED -> BUILDFAIL   (needs Time#iso8601)
test_nil_guard_param_narrow        REFUSED -> BUILDFAIL   ("up" given Nil)
test_nil_time_return_guard_narrow  REFUSED -> BUILDFAIL   (same, nil-parameter widening)
test_nil_time_return_narrow_arms   REFUSED -> BUILDFAIL
test_nil_time_return_narrow_begin  REFUSED -> BUILDFAIL
test_nil_time_return_narrow_case   REFUSED -> BUILDFAIL
test_nil_time_return_narrow_logic  REFUSED -> BUILDFAIL
test_nil_time_return_narrow_rescue_mod REFUSED -> BUILDFAIL
test_time_strftime_epoch_zone      REFUSED -> PASS
test_time_year_zero_padded         REFUSED -> DIFF
```

`test_time_year_zero_padded` also calls `t.inspect`, so the `Time#inspect` arm
was added in the same step: Crystal's `…:20Z`/`+09:00` spelling is wrong for
every one of its seven inspect lines. With both arms its first seven lines are
byte-identical and it then crashes at `Time.utc(10000, 1, 1)` — Crystal's
`Time` range is 1..9999, Ruby's is not. The year arrives through a block
parameter, so no emit-time guard can see it. Disposition: structural, to be
inventoried when the next full run makes it a DIFF.

The eight BUILDFAILs are the nil-argument parameter gap (a method parameter
inferred `String` while a call site passes a literal `nil`; Ruby's body guards
it) — the same widening family as the boxed-parameter rung, not a strftime gap.

## Conclusion

Landed: the verified-directive rewrite for literal formats, and
`sp_time_inspect`. +1 PASS, 0 PASS lost, 8 new BUILDFAIL rows (M3 debt behind the
parameter-widening rung), 1 structural DIFF (`Time` year range).
Expected at HEAD: **PASS 1,100**, DIFF 70, BUILDFAIL 350, REFUSED 6,417.
