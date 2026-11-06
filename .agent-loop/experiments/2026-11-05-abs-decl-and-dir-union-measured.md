# Absolute class declarations and the Dir union measured (iteration 748,
2026-11-05)

## Items probed

1. `test_compact_class_path_same_leaf` — `class Top::Foo` written inside
   `module M` (the frontier's next naming seam).
2. `test_boxed_dir_io_names` / `test_boxed_dir_inspect` — a Dir read out of a
   fresh mixed literal (`d = [Dir.open(p), 0][0]`).

## Measurements

1. Crystal accepts `class ::Top::Foo` inside `module M` (probed), so the
   declaration can stay in place, but the class body's lexical constant
   (`M__LIM`, resolved from `LIM` at the definition site) is then OUT of scope
   (`undefined constant M__LIM`). Hand-editing both (absolute declaration plus
   `M::M__LIM`) builds past that, and the program then stops on a THIRD
   naming seam: `X::Foo::LIM` (a 3-segment constant path whose middle is a
   collision-renamed class) is emitted `Foo::X__Foo__LIM`, so the two-segment
   const-path fix from iteration 746 does not generalise to 3 segments. The
   rung therefore needs (a) absolute declarations, (b) qualifying the body's
   lexical constants through the physical enclosing module, and (c) the
   multi-segment constant-path mapping — three pieces, so it was not attempted
   this turn.
2. Extending iteration 737's fresh-literal cast to `TY_DIR` does narrow
   `d` to `Dir`, but the method translation arms key on `comp_ntype` (still
   `Dir | Int64`), so `to_path`/`read`/`tell`/… are not rewritten and the
   program still fails. Making the Dir/IO arms see a fresh-literal cast means
   threading a receiver-kind helper through every `comp_ntype == TY_DIR` arm —
   the same "the emitter does not know the emitted union's members" gap parked
   in BLOCKERS.

Both probes were reverted; the tree is at the iteration-747 HEAD.

## Conclusion

The remaining cheap-looking items are all the parked union-member / class-name
model work. Gate green (`--fast`). Counts unchanged: **PASS 1,653 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 264 / REFUSED 7,209**.
