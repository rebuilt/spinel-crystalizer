# Iteration 393: the `select` keyword parse error probed (reverted)

## Hypothesis

`test/inherited_cmethod_self_call_override.rb` is a BUILDFAIL whose error is a
SYNTAX error in the emitted program: `p([self.to_s(), select(), pick()])` —
Crystal's `select` is the channel keyword, so `select()` does not parse. Inside
a class method the bare call is the class's own method, which `self.select`
spells unambiguously; the program would then reach `AddTest.select()`, which
iteration 346 already refuses by name (a class-value call), so the result should
be an honest REFUSED.

## Experiment

An arm in `cr_emit_call` for a bare `select()` inside a method
(`self.select(args)`) does NOT fire for this program: a debug print shows the
arm is never reached. The call is inside an ARRAY LITERAL argument, and that
path emits the call without going through `cr_emit_call`'s default branch (the
`cr_emit_expr`/operand path for a `CallNode` reaches `cr_emit_call_special`
directly), so the prefix/rewrite has to live at the expression emission site or
in `cr_emit_call_special`.

## Result

Reverted; no source change. The program stays a BUILDFAIL (syntax error). The
finding is recorded so the next attempt places the `self.` rewrite where the
expression emitter actually goes (`cr_emit_call_special` or the `NK_CallNode`
case of `cr_emit_expr`).

## Conclusion

The `select` keyword clash is a real emitter defect (invalid Crystal emitted),
but its fix must be applied on the expression path; and the program it unblocks
then reaches the class-value refusal, so the gain is BUILDFAIL→REFUSED.

Counts hold: PASS 1,265, DIFF 66, BUILDFAIL 286, REFUSED 6,320.
