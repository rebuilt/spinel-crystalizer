# 2026-12-01 — the Enumerable quantifiers `any?` / `all?` / `one?`

Item: the largest coherent, non-parked sole-obstacle bucket of the fresh census
(`JOBS=24 scripts/crystal_obstacle_survey.sh`, 9,159 programs, 6,623 refused,
2,294 sole-obstacle). The census's big buckets are all parked value models
(method-not-in-subset 477, exception-catch 198, poly ivar 164, pattern matching
80, lambda/proc 79, 64-bit overflow 64, immutable-String `<<` 61, keyword-hash
55, class-body statement 43, keyword/rest 38, poly-yield 37, multi-assign 34,
class value 34, Object-no-such-method 32). The compiler-synthesized helper
bucket is the first one with a pure spelling gap in it:
`__enum_any?__0` 5, `__enum_all?__0` 4, `__enum_all?__1` 1, `__enum_one?` 0.

## Hypothesis

`cr_enum_passthrough` reconstructs `recv.m(args) { blk }` for a desugared
Enumerable builtin, but its allowlist lacks `any?`, `all?` and `one?`, so every
call refuses with `a compiler-synthesized helper call (__enum_any?__0)`. For an
Array or Range receiver Crystal's own `any?` / `all?` / `one?` answer Ruby's:
the block form is the same predicate, the pattern form compares with `===` in
both, and the no-block form is Ruby's truthiness rule. A Hash receiver is
deliberately not claimed (Crystal yields a Tuple where Ruby yields a `[k, v]`
Array), and a widened receiver could be one.

## Probe (Crystal 1.21)

```crystal
p (1..5).all?            # true    (Ruby true)
p (1..5).any?            # true    (Ruby true)
p (1..5).none?           # false   (Ruby false)
p (1..1).one?            # true    (Ruby true)
p (1..5).one?            # false   (Ruby false)
p (1..5).all? { |x| x > 0 }  # true
p (1..5).all?(Int32)     # true    (Ruby all?(Integer) true)
p (1..5).none?(String)   # true
p (1..5).any?(String)    # false
p [{1,2},{3,4}].each_with_index.any? { |x, i| i == 1 }  # true
```

All ten lines agree with CRuby 4.0.9.

## Change

`cr_enum_passthrough` (src/codegen_crystal.c): after the `each_with_index` arm,

```c
  /* Ruby's Enumerable quantifiers have Crystal's own answers on an Array or a
     Range ... */
  if (CR_ENUM_IS("any?") || CR_ENUM_IS("all?") || CR_ENUM_IS("one?")) {
    if (!ty_is_array(recv_ty) && recv_ty != TY_RANGE) return NULL;
    if (CR_ENUM_IS("any?")) return "any?";
    if (CR_ENUM_IS("all?")) return "all?";
    return "one?";
  }
```

## Measurements at HEAD

- After the change, `SPINEL_CRYSTAL_WHYS=1` clears four of the ten sole-obstacle
  programs (4 others keep the same reason because their receiver is poly /
  `each_with_index` / an ivar, which the Array/Range gate deliberately keeps
  refused): `test/issue_3046`, `test/range_blockless_predicates`,
  `test/is_a_string_narrow_to_primitive`, `test/raise_only_method_value_overridden`.
- Emitting and building those four: three are byte-identical to CRuby 4.0.9
  (`range_blockless_predicates`, `is_a_string_narrow_to_primitive`,
  `raise_only_method_value_overridden`); `issue_3046` stops at
  `Process::PRIO_PROCESS`.
- Manifest delta is exactly SIX programs (2,543 → 2,549 emitted / 6,610
  refused): the four above plus `test/predicates_on_boxed_array` (next seam: a
  `(Array(Array(Int64 | String)) | Int64 | Nil)` receiver's `map`) and
  `test/while_hoist_skips_block` (next seam: a block call inside a `while`
  condition, spelled `do ... end`).
- All 205 programs whose logs mention `__enum_any?`/`__enum_all?`/`__enum_one?`
  are REFUSED at the baseline (a refusal cannot be a PASS), so no baselined PASS
  can be lost. The family subset re-ran:
  3 PASS / 3 BUILDFAIL / 199 REFUSED with exactly the six emissions above.
- The poly-receiver half (`@items.any?`, `x.each_with_index.any?`) stays refused
  on purpose: the emitted wrapper `Enumerator(T)` in the unconditional prelude
  has no quantifier methods, and touching that prelude re-emits all 2,549
  programs (the whole-corpus manifest delta the loop only lands with a full
  run). Adding those delegation methods is the cheap follow-up if a full run
  window opens.

## Result

3 REFUSED→PASS, 3 REFUSED→BUILDFAIL exposures, 0 PASS regressions, 0 new DIFF.
HEAD expects PASS 2,412 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 101 / REFUSED 6,610.
