# String#center/#ljust/#rjust with ONE argument (and a computed width)

Iteration 7 of the 2026-11-30 driver run. Item from STATE `## NEXT`.

## Hypothesis

Crystal 1.21 has `String#center(width)`, `#ljust(width)`, `#rjust(width)` and
agrees with CRuby on every probed shape (width >= size, width < size, negative
width, multibyte characters). The emitter only claims the 2-argument PAD STRING
form because its gate is `(argc == 2 || l_maybe)`, so a one-argument call on a
definite String falls to the name allowlist, which refuses `center` (and
`ljust`) outright. `step_prelude_order` additionally needs the width to be a
COMPUTED `begin ... end` expression; `--emit-types` shows the BeginNode argument
is analyzer type `int`, so it reaches the same gate.

## Probe: Crystal vs CRuby

/tmp/exp/center/p.cr, q2.cr, q3.cr, all built with `crystal build --release`
and diffed against `ruby -e`:

    "hi".center(10)   "    hi    "     same
    "hi".center(9)    "   hi    "      same
    "hi".ljust(6)     "hi    "         same
    "hi".rjust(6)     "    hi"         same
    "hi".center(3)    "hi "            same
    "hi".ljust(3)     "hi "            same
    "hi".rjust(3)     " hi"            same
    width < 0          unchanged        same
    "日本".center(6)   "  日本  "       same
    "日本".ljust(6,'-')                 same

Crystal REJECTS a Float width at compile time (`String#rjust(6.7)` ->
"expected argument #1 to be Int, not Float64") while Ruby truncates it, so the
gate keeps the existing `TY_INT`/`TY_BIGINT` width restriction; a Float width
still refuses by name instead of becoming a build error.

## Exact change (src/codegen_crystal.c)

In the pad arm (`sp_*_s`), replace the `(argc == 2 || l_maybe)` condition with
one that also accepts a one-argument call on a DEFINITE String:

    -        (argc == 2 || l_maybe) &&
    +        (argc == 2 || l_maybe || lrt == TY_STRING) &&

The arm already emits `" "` as the pad when `argc == 1`, which is exactly Ruby's
default, and `sp_*_s` already raises Ruby's NoMethodError for a non-String
receiver.

Correct the stale allowlist comment that claims `ljust`/`center` "do not exist
in Crystal at all" (they do; the receiver-gated arm above decides them).

## Result

See the phase entry in docs/internals/crystal-backend.md and STATE.md.
