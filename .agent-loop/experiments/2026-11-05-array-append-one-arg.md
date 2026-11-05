# One-argument `Array#append`: the alias follows `push` (1 REFUSED→PASS, 1 exposure)

Date: 2026-11-05 (iteration 702).

## Frontier item

STATE item (2): the one-argument `Array#append` remainder — iteration 686
measured five REFUSED→BUILDFAIL exposures when EVERY `append` was translated
and therefore gated the translation to `argc >= 2`. This iteration re-measured
the remainder to find where the alias is still not `push`.

## Measurement

Enabling one-argument `append`→`push` and rebuilding the five programs showed
each reaches a DIFFERENT emitter arm, and the decisive one is the BOXED-STORE
arm: its `bm` rename mapped `prepend`→`unshift` but left `append` spelled
`append`, so a widened `Array(SpValue)` receiver emitted `.append(...)` — a
method Crystal does not define. The remaining failures were the emitter's own
name-keyed SCANS (`cr_find_pushed_elem` and the related push scans), which
listed `push`/`<<`/`unshift` but not `append`, so a typed literal pushed a
foreign value with `append` was never widened to the boxed carrier.

## Implemented

1. The boxed-store arm's receiver-name map: `append` → `push` (alongside
   `prepend` → `unshift`).
2. Every push/`<<`/`unshift` NAME-KEYED SCAN in the emitter also accepts
   `append` (element-type pinning, lift detection, the mutation/nil-tolerance
   scans). The EMISSION arms are untouched except for the receiver-name map, so
   an `append` whose push-shaped receiver the push arm does not cover keeps the
   existing named refusal.

## Result

`test_array_local_append_prepend_widen` REFUSED→**PASS**, byte-identical to
CRuby (`a.append(nil)` on an int literal now widens to the boxed carrier and
emits `.push(sp_box(nil))`).

Manifest delta: exactly TWO programs — the PASS above and
`test_ptr_array_push_poly_value` REFUSED→BUILDFAIL (one recorded exposure). The
exposure is honest and pre-existing: replacing its `a.append(...)` line with
`a.push(...)` emits the SAME failing code (`undefined method 'm' for SpValue`
at `nodes << nodes.last.m(...)`), i.e. the alias now behaves exactly like
`push`. The other three measured programs stay REFUSED because their
push-shaped receivers (a parameter/local lift form and a splat literal) are not
covered by the push arm either.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
