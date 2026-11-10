# 2026-11-09 — Regexp.new with a nilable/union pattern (+1 PASS)

## Hypothesis

Iteration 823/824's residual `test_regexp_new_options_arg` refuses at its
destructured block parameter: `[["a", 3]].each { |s, g| Regexp.new(s, g) }`
binds `s = sp_masgn_at(elem, 0)`, whose Crystal type is the literal array's
element union (`Int64 | String`), because the array literal `[["a", 3]]` is
`Array(Int64 | String)`. The two-argument arm only claimed `String`-shaped
patterns, so the program stayed refused.

## Measurement

CRuby's TypeError for a bad pattern, probed:

- `Regexp.new(nil)` → `TypeError: no implicit conversion of nil into String`
- `Regexp.new(5)` → `TypeError: no implicit conversion of Integer into String`

`sp_ruby_class_name` is part of every program's prelude (not gated), so the
message can render Ruby's names. Crystal overload resolution was probed: with
`String`, `String?` and an unrestricted overload, a `String?` argument picks
`String?`, a `String` picks `String`, and a union splits per member.

## Change

- The 2-arg `Regexp.new`/`compile` gate also accepts a local read whose analyzer
  type is `TY_UNKNOWN`/`TY_POLY` (the destructured-parameter shape).
- `sp_regexp_new` gains a `String?` overload (nil raises Ruby's TypeError) and a
  generic overload dispatching `SpStr`/`String` and raising
  `no implicit conversion of <Ruby class> into String` otherwise; the gated
  block also emits `class TypeError < Exception`.
- The OPTIONS argument is emitted with `nil_ok` set: Ruby reads the option from
  its value, so a missing Hash key is nil (`h["nope"]` emits its `[]?` form)
  rather than Crystal's raising read.

## Result

`test_regexp_new_options_arg` REFUSED→**PASS**, byte-identical to CRuby (its 13
lines of options/`#options`/match results). Manifest delta is exactly the 5
`Regexp.new`-options programs, all re-run PASS (the four earlier gains re-emit
the changed helper text and hold). No PASS regression, no new DIFF.

## Conclusion

Land. Counts at HEAD: PASS **1,739**, DIFF 32, EXITDIFF 2, BUILDFAIL 201,
REFUSED 7,185.
