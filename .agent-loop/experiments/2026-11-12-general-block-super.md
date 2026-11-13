# General block-`super` rung (iteration 959)

## Hypothesis

`cr_super_ok` refused every `super` that carried a block up front. For a
LITERAL block (`super { ... }`, `super(args) { ... }`) the block is exactly the
block the parent's `yield` runs, so the call is a verbatim Crystal `super`
once the resolved parent is known to yield it. Two measured sub-shapes:

- the existing `argc >= 0 && ps->yields` refusal ("explicit arguments to a
  yielding superclass method") is right only for a BLOCKLESS explicit-arg
  super (Ruby forwards the caller's block there, and there is none), and must
  be skipped when the call carries its own block;
- `NK_SuperNode` (explicit args) dropped its block entirely, unlike the
  `NK_ForwardingSuperNode` arm iteration 958 widened.

## Measurement at HEAD (before)

    SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/bundle_classd_48.rb -S
    -> unsupported=1 "a `super` with a block argument" (the whole program)
    test/super_literal_block_explicit_return.rb   -> unsupported=2 (the whole program)
    test/super_literal_block_yielding_parent.rb   -> unsupported=7 (the whole program)

## Change

- `cr_super_ok`: only a non-literal block node (`&block` / `&method(...)`)
  keeps the "a `super` with a block argument" refusal. In the emitted-parent
  walk a literal block must have `ps->yields` (else the named refusal "a
  `super` with a block to a method that takes no block"), the explicit-arg
  yielding refusal is gated on `!plain_block`, and the "forwards the call's
  block" arity guards are skipped for a literal block.
- `NK_SuperNode`: append the block through `cr_emit_block` exactly as the
  forwarding arm does.

A third shape was measured and turned into a NAMED REFUSAL:
`test/super_into_returning_yield`'s `R#run` is a bare `super` in a method the
analyzer marks yielding (so it is emitted `def run(a : Int64, &)`).
Crystal 1.21 cannot resolve `super` at all inside a method that declares a
block parameter when the parent takes a block:
`undefined method 'run' for Object` (minimal probe; `super(a)` fails
identically, while `super(a) { |*a| yield(*a) }` works). The program is
REFUSED at the baseline, so the new named refusal keeps it REFUSED instead of
exposing a build error. Its unblock is spelling that wrapper block, which
needs the enclosing method's whole parameter list.

## Result

    test/bundle_classd_48                    REFUSED -> PASS
    test/super_literal_block_explicit_return  REFUSED -> PASS
    test/super_literal_block_yielding_parent  REFUSED -> PASS

All three are byte-identical to CRuby (`diff -u` clean, exit 0). Manifest
delta is exactly those three programs; the 579 corpus programs whose source
mentions `super` re-ran through the corpus harness (49 PASS / 5 BUILDFAIL /
525 REFUSED) with no transition other than these three (plus the two
still-unadopted gains of iterations 956 and 958).

`test/super_block_yields_on` and `test/zsuper_fills_parent_rest_block` stay
REFUSED exactly as the handoff predicted (block parameters and keyword+rest
parameters are their own seams).

## Residual

- `&block` / `&method(...)` arguments and a `super` inside an included module:
  unchanged named refusals.
- A bare `super` from a `&`-declaring method to a yielding parent (the
  wrapper-block spelling above).
- A block on a `super` whose parent is a BUILTIN Ruby class (`class S <
  String`) keeps the old refusal (the Object fallback is withheld there).
