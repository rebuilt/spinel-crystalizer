# The emitted class header/body for an inheritance chain (iteration 323)

## Hypothesis

`test_subclass_def_overrides_reader` and `test_implicit_reader_push_user_shift_def_getter`
both define a user class named `Box` and subclass it. Iteration 292's mangling
spells the DECLARATION `Sp_Box` (and the constant/type reads), but the class
header wrote the parent's RAW Ruby name, so `class BigBox < Box` inherited
Crystal's stdlib `Box(T)` — `generic type arguments must be specified when
inheriting Box(…)`.

## Experiment 1 — the superclass spelling

`cr_emitted_parent` carries only a parent in the same nesting, so the bare
mapped spelling resolves. Emitting `cr_class_type_name(parent, depth > 0)` gives
`class BigBox < Sp_Box`. The first program then builds, and its only remaining
difference is one line: `14` where the emitted program answers `2`
(`class E < A; include Tweak` with `Tweak#start` should answer 7 and double to
14).

## Experiment 2 — the reader that shadows the module

The analyzer records an inherited attr reader on the SUBCLASS, so E was emitted
with a synthesized `def start; @start; end`. In Ruby `include` inserts the
module between the class and its superclass, so Tweak#start must win over A's
reader; the copied reader in E wins over both. Reduced repro
(`/tmp/exp/incl/i1.rb`) shows the copy appears with or without the include.
Skipping a reader that an EMITTED ancestor already answers is exact (the
parent's reader reads the same ivar) and restores the Ruby order. Hand-patched,
the program is byte-identical to CRuby.

## Result

Manifest delta is 16 programs (8 baselined PASS, 8 BUILDFAIL), all with an
inheritance chain and an attr reader. Targeted runs over exactly those:
the 8 PASSes stay PASS, and `test_subclass_def_overrides_reader` is
BUILDFAIL→**PASS**; the other seven stay BUILDFAIL (their next gap is the
nilable-container read / poly-param family, e.g. `items().<<(...)` on
`Array(SpValue) | Nil`). No new DIFF, no inventory change. Expected at HEAD:
**PASS 1,223**, BUILDFAIL 345.
