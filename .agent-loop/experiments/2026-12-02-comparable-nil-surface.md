# The nil-answering `include Comparable` surface (phase n193)

## Hypothesis

A class body's `include Comparable` was refused whenever the class's `<=>` could
answer nil, because Crystal's generic `Comparable(T)` needs an `Int32`-answering
`<=>`. Ruby's Comparable is just a surface over `<=>`: the four ordered operators
raise `ArgumentError: comparison of X with Y failed` on a nil answer (or use the
sign of a Float answer), `==` answers false on nil and true for the same object,
and `clamp(Range)` checks the exclusive end first. Emitting that surface from the
class's own `<=>` should translate the class instead of refusing the program.

## Commands and measurements

Hand-patch first (`test/comparable_nil_spaceship`, include line stripped so the
program emits):

```sh
bin/spinel --target crystal /tmp/exp/cmp2/nil.rb -S > nil.cr
# insert def <(other) ... sp_cmp_int(self <=> other, self, other) < 0 ...
crystal build --release -o nil.bin nil.cr
diff -u test/comparable_nil_spaceship.rb.expected got.out   # identical
```

The hand patch is byte-identical, so the surface was implemented in
`cr_emit_cmp_surface`. Three seams surfaced while measuring the full 11-program
set and were fixed in the same rung:

1. `FDiff#<=>` returns a Float; `between?`/`clamp` go through `sp_cmp_any`, whose
   per-class `sp_cmp_user` overload only covered Int answers. Extending it to
   `TY_FLOAT` fixed `test_comparable_cmp_result_validation`.
2. Ruby's `Comparable#==` short-circuits on the same object (`bad == bad` is
   true even for an always-nil `<=>`); the emitted `==` now starts with
   `other.is_a?(Reference) && same?(other)`.
3. `Money.new(0).clamp(1..5)` with a foreign Integer operand raises through
   `sp_cmp_any`'s generic arm, which never calls the class's `<=>`. A
   `sp_cmp_user(x : C, y)` wildcard (gated on an untyped `<=>` parameter) calls
   `sp_cmp_int(x <=> y, x, y)`. The Integer end of `clamp(1...5)` also needs
   Ruby's `cannot clamp with an exclusive range` text, emitted by the gated
   `sp_clamp_int_range`.

## Result

Over the 11 sole-obstacle programs: 7 REFUSED→PASS, 1 REFUSED→DIFF
(`test_poly_eq_nil_user_eq`), 2 REFUSED→BUILDFAIL (`test_comparable_no_block_cmp`,
`test_const_alias_class_is_a`), 1 still REFUSED (`test_comparable_object_reopened`,
the reopened-Object include). Over all 74 corpus programs whose source includes
`Comparable`: 0 PASS regressions and no moves other than those ten. Manifest
delta is exactly 20 programs (10 newly emitted, 10 re-emitted helper users); all
20 were re-run.

The remaining DIFF is not this rung's: `def eq(r) = r == nil` over a poly value
emits `sp_box(r) == nil`, and `SpValue#==` compares the boxed raw rather than
calling a user class's own `==` (Ruby's `Always#==(nil)` is true), while the
`sp_val_eq` helper deliberately answers `nil == nil` for a nil side. That is the
boxed-equality model.
