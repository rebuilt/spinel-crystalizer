# `<=>` on two class-value constants folds to Ruby's ancestry answer

(iteration 790, 2026-11-06)

## Item

`test_class_spaceship` (`undefined method '<=>' for Dog.class`).

## Measurement

Ruby's `Module#<=>` compares two class objects by ancestry: same class → 0,
subclass → -1, ancestor → 1, unrelated → nil (verified: `Dog <=> Animal` → -1,
`Animal <=> Dog` → 1, `Dog <=> Dog` → 0, `Dog <=> Cat` → nil). Both operands are
statically known user classes in the program, and Crystal's metaclasses have no
`<=>`.

## Change

The `<=>` binop folds statically when both sides are class-name constants that
name emitted, non-native user classes: walk the class table's parent links for
the two ancestry directions and emit `0`, `-1`, `1` or `nil` directly.

## Result

Manifest delta exactly ONE program: `test_class_spaceship` BUILDFAIL->**PASS**,
byte-identical to CRuby. No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,704 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 223 / REFUSED 7,198**.
