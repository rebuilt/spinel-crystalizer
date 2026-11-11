# The mutable-String block parameter, the mutating receiver, and the frozen element (iteration 918)

Date: 2026-11-11
Item: `test/iter_elem_handed_to_appender.rb` as the mutable-String
block-parameter rung (STATE `## NEXT`, pieces 1–3 from iteration 917's
experiment `2026-11-11-frozen-string-concat.md`).

## Measurement

The three pieces iteration 917 named were re-measured by hand-patching the
emitted program in `/tmp/exp`:

1. `def gc(e : String)` -> `String | SpStr` alone advances the build to
   `sp_mut_slice(n[0_i64]?, 0_i64, 3_i64)` ("expected SpStr, not (SpStr |
   Nil)") for `p n.map(&:size), n[0][0, 3]`.
2. Patching that receiver read to `n[0_i64]` (no nil-tolerant `[]?`) makes the
   program build and run; its ONLY divergence is the last probe, which prints
   nothing where CRuby prints `FrozenError`.
3. Patching `o = ["fz"]` -> `o = [SpFrz.freeze("fz")]` and making the String
   arm of the shovel check the registry (`SpFrz.check(s)`) gives output
   **byte-identical to CRuby** (11 lines).

Conclusion: three pieces, as recorded; (1)+(2) alone turn BUILDFAIL into a DIFF.

A second measurement corrected an assumption in the handoff: `gc`'s body is
emitted `e.concat(LONG)`, and `String#concat` does not exist in Crystal 1.21 —
but a `String | SpStr` PARAMETER is monomorphized per call site, and no call
site passes an immutable String, so only the `SpStr` arm is type checked and
the call builds. That is why the parameter marking alone is the right fix for
this seam, and why `sp_concat_n`'s generic body stays the recorded residual.

## Landed

1. **The block-parameter marking.** `cr_value_is_spstr_array_lit` follows a
   local to its single write and recognises an array literal whose elements are
   all mutable Strings (`cr_value_is_spstr_unordered`, so the emission-order
   name sets are not needed); `cr_read_is_spstr_elem_param` matches a block's
   FIRST parameter over such a receiver; `cr_scan_is_spstr_d`'s local-read arm
   consults it, so `cr_scan_spstr_params` marks the callee's String parameter
   `String | SpStr`.
2. **The mutating receiver is not nil-tolerant.** The two `sp_mut_slice`
   arms clear `nil_ok` while emitting the receiver, so `p a[0][0, 3]` slices
   `a[0]` rather than `a[0]?`. This is a latent bug for any
   `p x[i][start, len]` shape.
3. **The frozen bit through a container element.** `x.freeze` on a definite
   String now emits `SpFrz.freeze(<expr>)` instead of a bare no-op (the
   registry keys a Reference by `object_id`, so the element and the block
   parameter are the same object and an unrelated equal-content String is not
   conflated), and a program with a `freeze` call emits
   `sp_str_shovel_frz` — the same three `String`/`SpStr`/union overloads with
   `SpFrz.check` on the String arms — which the `<<`-on-a-`String | SpStr`
   parameter arm selects. Programs without a freeze call keep the plain
   `sp_str_shovel` from the unconditional prelude, so no helper was added to
   that prelude.

## Result

Manifest delta is exactly 14 programs (every program whose emission mentions
`freeze` in these shapes). A 361-program targeted corpus run (`*.freeze` plus
every `a[i][x, y]` shape) reports `test_iter_elem_handed_to_appender`
BUILDFAIL->**PASS**, 0 regressions; the three changed programs that fell outside
that list (`bareword_freeze`, `ivar_set_array_widen`,
`string_hash_fresh_value_compat`) re-ran PASS in a second subset run. Gate green,
no new DIFF. Recorded counts at HEAD: PASS 1,848 / DIFF 33 / BUILDFAIL 140 /
REFUSED 7,136.

Residual (no corpus program today): `sp_concat_n`'s generic body still cannot
take a plain String receiver (Crystal 1.21 has no `String#concat`), and a
`freeze` on a mutable `SpStr` is still refused.
