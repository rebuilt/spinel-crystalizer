# Reopened-builtin dispatch: three coordinated pieces

Iteration 643 (2026-11-04). No source change: the target was measured by
hand-patching the emitted program.

## The item

`test_yield_receiver_builtin_reopened` reopens `Integer` with literal-bodied
`abs`/`itself`/`-@` and `Float` with `magnitude`, then calls them on a `yield`
whose block answers an Integer or a Float at each site. The emitter reopens the
Crystal structs, so `Int#abs` overrides the method Crystal's own stdlib calls
(`self >> count.abs`) and the build breaks.

## Measured hand-patch

Removing the reopened `Int#abs` (keeping the old `class Integer` reopen for the
other names) leaves the user's `abs` unanswerable; adding a site dispatch
`yield.is_a?(Int64) ? "int-abs" : yield.abs` builds and answers the first two
lines. Then `-3.magnitude` fails: Crystal has no `Integer#magnitude` (Ruby's
alias of `abs`); defining `def magnitude() abs() end` on Int fixes it. The last
difference is `-@`: the reopened `def -()` on Int does NOT take effect for
Crystal's unary-minus operator (`p(-5)` still answers -5 with the reopen
present), so `negated { 5 }` printed -5 where Ruby prints [1].

## Conclusion

A working reopened-builtin model needs, together: (1) skip the colliding
literal-bodied method and emit it as a helper, (2) a per-name dispatcher with
the builtin fallback (and `Integer#magnitude = abs`), and (3) route the unary
operator forms through the same dispatcher. Piece (1) alone makes the program
worse (an undefined method); pieces (1)+(2) still miss the operator. The tree is
left at HEAD; the implementation is deferred to a turn that can land all three
with the targeted subset.

Also noted: every other `magnitude` user in the corpus
(`test_integer_extra_methods`, `test_builtin_row_recv_once`, …) is refused for
additional unsupported names (`abs2`, `polar`, synthesized helper calls), so a
magnitude translation alone buys nothing.
