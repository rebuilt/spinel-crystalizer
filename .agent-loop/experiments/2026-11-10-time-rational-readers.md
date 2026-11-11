# Time's Rational-valued readers (`to_r`, `subsec`) and Time element reads

Date: 2026-11-10 (iteration 888)
Frontier item: the Time READER family from the BUILDFAIL survey of run
`20261110-191314`.

## Targets

`test_time_in_container_accessors` (`undefined method 'tv_sec' for Time`) and
`test_time_at_subsec` (`undefined method 'subsec' for Time`).

## What the two programs need

```
time_in_container_accessors: a001[0].tv_sec, a001[0].to_r, h003[:k].tv_sec,
                             t.tv_sec, t.to_r, a001[0].to_i, a001[0].year
time_at_subsec:              Time.at(1_600_000_000, 500_000).usec,
                             Time.at(0, 500_000).subsec,
                             Time.at(100, 250_000).nsec
```

The existing Time surface answers `usec`/`nsec`/`to_i`/`year` on a static Time
(or a `round`/`floor`/`ceil` result); it has no `to_r` and no `subsec`, and the
field arms did not fire on an element read of a container literal.

CRuby probe (`ruby 4.0.9`):

```
Time.at(0).subsec            -> 0            (Integer, NOT (0/1))
Time.at(0,1).subsec          -> (1/1000000)
Time.at(0,1,:nanosecond).subsec -> (1/1000000000)
Time.at(-0.5).subsec         -> (1/2)
Time.at(-0.5).to_r           -> (-1/2)
Time.utc(2020,1,2).to_r      -> (1577923200/1)
```

So `to_r` is always a Rational of the exact instant, and `subsec` is the
fraction reduced out of the nanosecond field, or Integer 0 when the nanosecond
field is zero.

## Experiment (hand-patched emitted `.cr`)

A minimal value plus three helpers was appended to both emitted programs:

```crystal
struct SpRational   # num/den; inspect "(n/d)", to_s "n/d"
def sp_rat_make(n, d)   # reduce by gcd
def sp_time_to_r(t)     # (to_unix*1e9 + nanosecond) / 1e9
def sp_time_subsec(t)   # 0 if nanosecond == 0, else nanosecond / 1e9
```

`tv_sec` was hand-spelled `to_unix` on the element read.

Result: **both programs byte-identical to CRuby** (`diff` empty), including
`Int64 | SpRational` printing through Crystal's `p` (a union renders its
runtime member's `inspect`).

Conclusion: the model is sound; only the emitter's gates were missing.

## Landed

- `cr_time_lit_all` / `cr_expr_is_time_elem`: a `[]` read of an array or hash
  literal (or of a local whose only write is one) whose EVERY element is typed
  `TY_TIME`; a mixed literal stays out, since its Crystal element type is a
  union with no `nanosecond`/`to_unix` member.
- the `tv_sec`/`gmt?` rename and the Time-field arm both accept that read;
- `to_r`/`subsec` emit the gated `sp_time_to_r`/`sp_time_subsec`
  (`uses_time_rational`), with the `SpRational` struct and reduction helper
  appended only to a program that asks.

Manifest delta is exactly 3 programs: the two targets (BUILDFAIL->PASS) and
`test_time_in_container`, whose `b[0].to_f` now takes the Time-field arm
instead of the poly helper — re-run, still byte-identical to CRuby.

## Deliberately out of scope

The rest of the Rational surface (`Rational` literal/`Rational()` calls,
`/`-results, `to_r` on Integer/Float/String/nil) is unchanged: this rung only
gives Time two spellings of the value, and a program that then does Rational
arithmetic on them still stops at its next seam.
