# A scalar multiple-assignment RHS with an already-declared target

Iteration 21 of the resumed loop (2026-11-13). Item:
`test/masgn_param_target_widens.rb` (`def scal(x); a, x = 4; p [a, x]; end`).

## Hypothesis

Ruby's `a, b = v` with a non-Array `v` is `a = v; b = nil` (CRuby's
`rb_vm_masgn` reads the value as a one-element list when it has no `to_ary`).
Crystal instead indexes the right side: `a, x = 4_i64` is
`undefined method '[]' for Int64`.

The emitter already had that exact rule (`cr_emit_stmt`'s `NK_MultiWriteNode`
arm, "A statically NON-ARRAY RHS"), but it required every target to be a FRESH
local (`nameset_has(&g->locals, nm)` false). In this program `x` is a
parameter that the earlier `x = 7` / `x = nil` shapes of the file already
declare `Int64?`, so the arm fell through to the tuple path.

## Measurement

The item was pre-measured by the driver: hand-replacing the emitted
`a, x = 4_i64` with `a = 4_i64` / `x = nil` made the whole program build and
print byte-identical to CRuby. The emitted parameter is `def scal(x : Int64?)`,
so the nil assignment is representable.

After the change:

    bin/spinel --target crystal test/masgn_param_target_widens.rb -S > p.cr
    grep -n 'def scal' -A4 p.cr
    # def scal(x : Int64?)
    #   a = 4_i64
    #   x = nil
    #   p([a, x])
    crystal build --release -o p.bin p.cr && ./p.bin > got.out
    diff -u ref.out got.out   # IDENTICAL

Manifest delta is exactly that one program (`crystal_emission_manifest.sh
generate`: 9,159 programs / 2,068 emitted / 7,091 refused, one changed hash
line), and a one-program corpus-harness run reports PASS.

## Change

The scalar arm gains a second branch for the already-declared target shape.
It is gated narrowly so no existing emission moves:

- `mrest < 0 && mpost == 0` -- a splat/post target keeps its own arm (a
  non-literal splat RHS is still refused, as before);
- the type is a DEFINITE non-Array (`ty_is_array`, `ty_is_obj_array`,
  `ty_is_ptr_array`, `TY_POLY` and `TY_UNKNOWN` all excluded): a poly/unknown
  value may be an Array at run time, where Ruby does destructure;
- the RHS is not an array/hash literal (those have their own tuple paths);
- at least one target is already declared and every target has a name.

A target whose declared type cannot hold nil still fails to build, exactly as
the old emission did, so the rule can only turn a build error into a build (or
into Ruby's answer); it cannot change an emission that builds today.

## Result

`test_masgn_param_target_widens` BUILDFAIL -> PASS, byte-identical to CRuby.
0 PASS regressions (the changed set is the target alone). No new DIFF; the
inventory stays at 33 rows (0 fixable). Counts at HEAD: PASS 1,928 / DIFF 32 /
BUILDFAIL 106 / REFUSED 7,091.
