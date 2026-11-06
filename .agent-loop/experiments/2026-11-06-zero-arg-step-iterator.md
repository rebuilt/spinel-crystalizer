# A zero-argument `step` on a numeric union is one typed endless iterator

(iteration 767, 2026-11-06)

## Item

The union-member frontier's iterator `lazy` pair, measured on
`test_step_noarg_boxed_recv`:
`undefined method 'lazy' for Steppable::StepIterator(Float64, Nil, Int32)
(compile-time type is (StepIterator(Float64…) | StepIterator(Int64…)))`.

## Measurement

`n = pick(0)` is `Int64 | Float64`, so Crystal's zero-argument `step` produces
two distinct StepIterator instantiations; `.lazy` then has no single receiver
type. Crystal's Iterator has NO `lazy` method at all (`(1..).step(1).lazy`
fails to compile even for one type), so the only faithful route is one helper
iterator type plus a no-op `lazy`. The program's uses: `.first(3)`, `.size`
(Ruby: Infinity), `.lazy.map { }.first(2)`, `.take(2)`, and `.next` twice.

## Change

- Zero-argument `step` on a poly/union receiver emits `sp_step0(recv)`: a
  `SpStep0` class including `Iterator(Int64 | Float64)` whose `next` walks by
  one, whose `size` is `Float64::INFINITY`, and whose `take(n)` answers the
  materialized first n (Crystal's `Iterator#first(n)` is a lazy iterator). The
  non-numeric overload raises Ruby's NoMethodError.
- `.lazy` on a zero-argument `step` call is emitted as identity: Crystal's
  `Iterator#map` is already lazy, so `.lazy.map{…}.first(2)` keeps working.

## Result

Manifest delta exactly ONE program: `test_step_noarg_boxed_recv`
BUILDFAIL->**PASS**, byte-identical to CRuby (`[3, 4, 5]`, `Infinity`, `[6, 8]`,
`[3, 4]`, `3`, `4`, `[1.5, 2.5, 3.5]`). No PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,681 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 237 / REFUSED 7,208**.
