# 2026-11-03 (32) — `or_default_never_nil` needs exactly two pieces, and the gap-ivar machinery does not reach them (measured; no source change)

## The hand-patch proof

Patching the EMITTED Crystal for `test/or_default_never_nil` with exactly two
changes makes it byte-identical to CRuby:

1. the first read nilable — `a : Int64? = [1_i64, 2_i64][ARGV.size() + 3_i64]?`
   (the local is only ever used nil-tolerantly: three `||` left operands, one
   `||` right operand, and a print);
2. the ivar store padded — `@ram : Array(Int64?)`, the `[0] * 4` initializer as
   `Array(Int64?).new(4, 0_i64)`, and `@ram[i % 8] = v` through an
   `sp_aset_pad(@ram, i % 8, v)` helper that grows with nil.

So the row is not blocked on anything else: with those two spellings the program
matches line for line (verified by running both).

## Why the existing gap-ivar machinery does not fire

The emitter already has a nil-gap ivar model: `cr_scan_gap_ivars` pins an ivar
whose only write is a literal array in `initialize` and whose `[]=` index may
pass its length; `cr_emit_gap_ivar_decl` declares `Array(T?)`,
`cr_emit_gap_literal` widens the initializer and `sp_arr_gap_store` stores. Two
measured gaps kept it from firing here:

1. the initialize value is `[0] * 4` — a CALL (`*`), not an `NK_ArrayNode`, so
   the scan's literal test rejected it. An attempt to accept the
   one-element-literal-repeated `*` shape there (with the count as the length)
   compiled but did not pin anything;
2. the scan's read gate (`cr_gap_read_ok`) has no arm for an ELEMENT read of the
   ivar (`@ram[i]`): the read's parent is the `[]` call, which none of the
   existing rules (predicate, `&&`/`||` operand, `return`, method value, printed
   array literal, `next` under a predicate) matches — even though `@ram[i]` sits
   in a `||` whose result is nil-tolerant through the next arm.

## Next attempt

(a) teach `cr_scan_gap_ivars` the `[x] * n` literal and `cr_emit_gap_literal`
the `Array(T?).new(n) { x }` spelling (both drafted, neither sufficient alone);
(b) add an `cr_gap_read_ok` arm: an element read of the ivar is nil-tolerant when
its `[]` call is itself consumed nil-tolerantly (the same rules, one level up).
Then `test_or_default_never_nil` should pass with the declaration/store path the
model already has.

Reverted; the tree is at HEAD.

Counts unchanged: PASS 1,524 expected / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276.
