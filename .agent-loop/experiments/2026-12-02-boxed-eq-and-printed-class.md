# 2026-12-02 — `x == nil` on a poly value and `.class` in a printed literal

Target: `test/poly_eq_nil_user_eq.rb` (REFUSED at run `20261202-110533`, DIFF
at the n193 HEAD).

## Symptom

```
[Always, false, :ne]  (CRuby: [Always, true, :eq])
[Never, false, :ne]   (CRuby: [Never, nil, :ne])
[OwnNe, false, :ne]   (CRuby: [OwnNe, true, :ne])
[NilClass, ...] vs [Nil, ...]; [Integer] vs [Int64]; [Array] vs [Array(Int64)]
```

`def eq(r) = r == nil` emits `sp_box(r) == nil` (the union-parameter boxing arm
in the operator fallback). `SpValue#==` compares the raw value, and `SpBox`'s
`==` is `Reference#==`, so a user class's own `==` is never called. The `.class`
inside the `p [v.class, ...]` literal was emitted as Crystal's raw `.class`,
whose name is `Nil`/`Int64`/`Array(Int64)`.

## Cheapest discriminating program

Copy the emitted `.cr` and hand-patch `sp_box(r) == nil` → `r == nil`,
`sp_box(r) != nil` → `r != nil`:

```sh
cp prog.cr prog2.cr
# replace the two spellings
crystal build --release -o prog2.bin prog2.cr
./prog2.bin > got2.out
diff -u test/poly_eq_nil_user_eq.rb.expected got2.out
```

Result: every equality line matches CRuby (`Always true`, `Never nil`,
`OwnNe true`, `or_else` fallbacks); only the class names still differ. Crystal's
raw union comparison resolves per member: `Nil#==` is true, scalars are false,
and a user class's own `==(nil)` runs (Object#== identity otherwise) — exactly
Ruby's `rb_obj_equal` chain, and the answer may be any value, not Bool.

Then hand-patch the class render (`sp_class_of_exc` / `SpClassName`) and the
whole output is byte-identical.

## `.class` inside a printed literal

`cr_in_print_context` already walks array/hash-literal parents to the
`p`/`puts`/`print`/`pp` `ArgumentsNode`. The `.class` arm used only
`g->cur_ctx.class_render`, which `cr_emit_expr_raw` drops for the literal's
children. With the old binary (built from the pre-change tree):

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel_old --target crystal test/raise_class_alias.rb -S
# spinel-crystal-why: method 'class' is not in the Crystal subset
```

So the shape was REFUSED, not merely rendered wrong: claiming it through the
existing name shim turns two REFUSED programs into emitted programs.

## Implementation

1. The union-parameter boxing arm leaves a `== nil` / `!= nil` comparison
   unboxed, so the operands compare raw.
2. The `.class` arm treats `cr_in_print_context(g, id)` as a render position,
   so the existing `sp_class_of_exc` name shim answers `Integer`/`NilClass`/
   `Array` inside a printed literal.

## Measurement

Emission-manifest delta is exactly 4 programs:
`test_poly_eq_nil_user_eq` (changed), `test_poly_set_backtrace` (changed),
`test_raise_class_alias` (NEW-EMIT), `test_random_empty_float_range` (NEW-EMIT).
All four through `scripts/crystal_corpus.sh`:

```
PASS        test_poly_eq_nil_user_eq      REFUSED -> PASS (byte-identical)
PASS        test_raise_class_alias        REFUSED -> PASS
PASS        test_poly_set_backtrace       PASS held
BUILDFAIL   test_random_empty_float_range REFUSED -> BUILDFAIL exposure
```

`test_random_empty_float_range` now stops at its real next seam
(`Random#rand(Float range)`); its old refusal was the `.class` marker. 0 PASS
regressions, 0 new DIFF.
