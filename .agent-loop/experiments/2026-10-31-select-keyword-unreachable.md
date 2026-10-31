# Iteration 394: the `self.select` rewrite cannot be placed yet (reverted)

## Hypothesis (continued from iteration 393)

`test/inherited_cmethod_self_call_override.rb` emits `select()` inside an array
literal and Crystal parses `select` as the channel keyword. Iteration 393 showed
an arm in `cr_emit_call`'s default branch never fires; this iteration tried the
same rewrite at the TOP of `cr_emit_call_special`.

## Experiment

- The arm at the top of `cr_emit_call_special` does not fire either: the emitted
  line still reads `select()`.
- A debug print at the very top of `cr_emit_call` shows **zero** calls for that
  node — the `select()` inside `p([...])` is not emitted through `cr_emit_call`
  at all. The `p`/argument path has its own emitter for the literal's elements
  (the same path that renders `self.to_s()` for the sibling bare call), so a
  rewrite placed in either `cr_emit_call` or `cr_emit_call_special` cannot reach
  it.

## Result

Reverted; no source change. The program stays a BUILDFAIL whose emitted Crystal
is a syntax error. The finding is the reachability fact: the `p([...])` element
emission bypasses both call emitters, so the next attempt must start by
identifying that path (search for the array-literal emission used by `p`), or
refuse the bare `select` at its source.

## Conclusion

Two placements were measured and both are unreachable for this node; the fix
must live on the `p`-argument / array-literal element path.

Counts hold: PASS 1,265, DIFF 66, BUILDFAIL 286, REFUSED 6,320.
