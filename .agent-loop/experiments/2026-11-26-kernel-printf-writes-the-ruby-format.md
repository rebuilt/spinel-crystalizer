# 2026-11-26 — `Kernel#printf` / `IO#printf` write the Ruby-format string

Item: re-survey (iteration 106) → the frontier's per-method histogram, largest
coherent **spelling** gap. Phase n132.

## The survey

`SPINEL_CRYSTAL_WHYS=1` (exported — a bare prefix does not reach `bin/spinel`
under `xargs`, which produced an all-zero survey once) over
`scripts/crystal_obstacle_survey.sh` on the 9,159-program list: 6,734 refused,
2,127 with a sole obstacle. The largest sole-obstacle buckets are all parked
**value** models — proc/lambda 40, Method 39, Complex 25, class objects 24, ffi
18, the byte/encoding model (`b`) 9. The biggest coherent *spelling* gap was
`printf`: three programs whose only obstacle is a method the emitter never
translated at all (`printf` fell through to a user-method call and was refused).

## The translation

Ruby's `Kernel#printf(str, *args)` is `Kernel#format(str, *args)` followed by a
write to `$stdout`; `IO#printf` writes to that stream; both answer `nil` and
neither applies `$,`, `$\` or a trailing newline. Crystal's own `printf` runs C's
format engine — no `%b`, C's float rounding, no `%p` — so it cannot be used.
Crystal's `IO#write` takes only `Bytes` (measured), while `IO#print(str)` writes a
String verbatim and answers `nil`: exactly Ruby's `printf` behaviour. So both
spellings emit

```crystal
STDOUT.print(<the Ruby-format string>)      # Kernel#printf
(<recv>).print(<the Ruby-format string>)    # IO#printf
```

`<the Ruby-format string>` is what `Kernel#format` already renders: the arm body
was extracted **verbatim** into `cr_emit_fmt_value(g, id, argv, argc, b)` so the
two entry points cannot drift. It takes the call's RAW `argv`/`argc` (format at
`argv[0]`) because the binary-directive rewrite inside it does the
`argc > 1 ? argv + 1 : argv, argc - 1` shift itself — shifting at both ends
double-shifts, which is the first thing this experiment measured (wrong answer:
`printf("%d", 7)` rendered the ARGUMENT as the format).

## What is refused, and why (measured against this tree)

A literal format carrying a **Float** directive (`e E f F g G`, detected by
`cr_fmt_float_directive` over the directive's flags/width/precision) is refused
by name, because Crystal's sprintf

- rounds a fixed precision on the exact binary value: `"%.2f" % 2.675` → Ruby
  `"2.68"`, Crystal `"2.67"`; and
- raises `Expected a float, not #<V:0x…>` for an object that answers only `to_f`.

`Kernel#format`/`#sprintf` have the same divergence and are **left exactly as
they stand** — their behaviour is baselined, and a change there is not this
step's measurement. `Kernel.printf` (a class-value receiver) keeps the shared
arm's refusal; nothing in the corpus reaches it.

## Measurement

```
$ printf '%s\n' <the 11 non-REFUSED printf/format/sprintf programs> \
      test/printf_percent_b.rb test/format_fixed_precision_rounding.rb \
      test/format_float_user_to_f_printf.rb > /tmp/pf106b.txt
$ bash scripts/crystal_corpus.sh /tmp/pf106b.txt /tmp/pf106b 12
   PASS 12  DIFF 1  REFUSED 2
```
Against the baseline: all **11** baselined PASSes hold, the one DIFF
(`test_struct_block_anonymous_name`) holds, `test_printf_percent_b` goes
**REFUSED→PASS** byte-identically (`1010 / 00000101| / 0b101 101 / x=7 b=111
s=ok / "11111111" / "000000110"`), and the two float-directive programs stay
REFUSED — with the new, honest reason (`crystal_status`'s honesty gate does not
compare reason text, and neither was ever a PASS).

Manifest delta is **exactly one program** (`test_printf_percent_b` now emitted;
2,426 emitted / 6,733 refused of 9,159), which is the authoritative proof that
extracting the `format` arm body changed no other program's emission.

The ledger gains `expect_agree "printf_writes_the_ruby_format"`: `%d`/`%s`,
width and flag forms, `%b|%08b|%#B`, `%p` with `nil` and an Array, `%x %o %c`,
an `IO#printf` on `$stdout`, and `p printf(...)` proving the `nil` answer, with
`STDOUT.print` pinned as the emitted spelling. Gate green
(`agree=139 refuse=17 diverge=0`).

## Next from here

The two float-directive programs want Ruby's float rendering (`dtoa`-correct
`%f`/`%e` plus a `to_f` coercion) — the same engine `Kernel#format` needs, so it
is one rung for both entry points, not two.
