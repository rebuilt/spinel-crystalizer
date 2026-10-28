# 2026-10-28 — `Hash#key?` → `has_key?` (+3 PASS); `freeze` measured and left refused

## Selected from a rebuilt histogram

A fresh sole-obstacle method histogram over the whole corpus now reads `<<` 41,
`method` 37, `proc` 31, `Rational` 30, `class` 22, `respond_to?` 20, `strftime`
16, `lazy` 16, `freeze` 15, `Complex` 15, `at` 11, `lambda` 10,
`instance_exec` 10, `stat` 9, `slice!` 9, `new` 9 — the free method-table rungs
(`equal?`, `eql?`, `then`) are gone. Two candidates were tried.

## Landed: `Hash#key?` is `has_key?`

Crystal's Hash has `has_key?` and no `key?`; Ruby's `Hash#key?` *is* `has_key?`
(same key comparison, same answer). The name is now translated for hash
receivers and the per-type refusal is removed.

The first measurement gave **3 PASS + 1 DIFF**: `test_hash_range_key` diverges on
a *Range* key, because Ruby compares hash keys with `eql?`+hash while Crystal's
`has_key?` uses `==`+hash, and the two disagree for a Range whose endpoint
classes differ (`(1..2).eql?(1..2.0)` false, `==` true). A narrow refusal for a
Range argument (both `TY_RANGE` and `TY_FLOAT_RANGE`) keeps that program
REFUSED; the arm fires before the rename.

Measured after the narrowing: **3 PASS / 1 REFUSED / 4 BUILDFAIL / 0 DIFF**
(`default_nil_param_with_str_return`, `infer_trailing_raise_return`,
`issue_3028`). No baselined-PASS program calls `.key?`. Manifest diff: those 7
programs, all baselined REFUSED.

## Measured and left: `freeze` (15 programs)

`freeze` as a no-op answering the receiver (the `CONST = value.freeze` idiom)
gave **9 PASS / 2 DIFF / 3 BUILDFAIL / 1 REFUSED**. Both DIFFs are exactly the
frozen-state semantics: `test_issue_3078` mutates a frozen object and expects
`FrozenError` (we print the mutated value), and `test_struct_block_constant_init`
prints past an uncaught frozen error. A no-op cannot answer those, and `frozen?`
stays refused either way (answering false would silently disagree). So `freeze`
needs a real frozen flag on the value model — worth 9 measured PASSes for a
future rung, not a call-arm tweak. Reverted.

Expected adopted-relative counts: **PASS 1,037**, DIFF 71, BUILDFAIL 320,
REFUSED 6,517.
