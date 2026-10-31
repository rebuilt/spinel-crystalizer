# Iteration 382: the nilable-subject case lowering builds but still diverges (reverted)

## Hypothesis

`case @op when ..1` over a nilable ivar failed inside Crystal's own
`Range#includes?` (`range.cr:280`), which cannot take a nilable value. A lowering
that guards the subject — `if v.nil? then <nil label body> else case v.not_nil!
… end end` — should reproduce Ruby's "a nil subject matches no range".

## Experiments

1. First cut: the inner `case` lost its `else` (the else emission was gated on
   "no nil clause"), so `phase` answered "" and the binary later crashed
   (`Unbound?` no: `Index out of bounds` in `gc/boehm.cr`). The else belongs to
   the NON-NIL case and must always be emitted; when there is no nil label its
   body is also the nil answer.
2. With that fixed the program BUILDS, and only its last two lines diverge:
   `fetch` emits `@code[i]` and the loop calls `cpu.step(7)` / `step(100)` past
   the 7-element array — Crystal raises IndexError where Ruby answers nil. That
   is the index-read `[]?` rule (the read's `nil_ok`), a separate piece.

## Result

The lowering alone turns `test_case_nilable_int_subject` from BUILDFAIL into a
NEW **DIFF** (manifest delta 1 program). A new divergent DIFF is not a gain and
would need an inventory row, so the change is reverted; the program keeps its
build error until the index-read piece lands with it. No PASS change, no
regression.

## Conclusion

The case lowering is correct in shape (it builds and matches every line up to the
out-of-range reads); it needs the `[]?` read rule for `@code[i]` to be an exact
pair. Recorded here so the next attempt starts from the measured code.

Counts hold: PASS 1,262, DIFF 66, BUILDFAIL 291, REFUSED 6,318.
