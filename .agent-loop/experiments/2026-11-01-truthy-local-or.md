# 2026-11-01 — a provably truthy local short-circuits `||` (1 PASS)

## Item

`test_and_arm_returns_nil` has `p((a || a.analyze).name)` with `a = Att.new`.
Ruby answers `a` (truthy) and never evaluates the right arm, so `.name` is
`"n"`. Crystal types `a || a.analyze()` as `Att | Nil` (the right arm answers
nil), so `.name` does not compile. The same file's `ensure_analyzed`
(`att && att.analyze`) failed on the second `att()` being `Att | Nil`: a bare
generated reader over a nilable ivar.

## Change

- `cr_lit_truthiness` also answers 1 for a local with exactly ONE write to a
  provably non-nil value (a constructor call, or a non-nil literal/array/hash),
  and only when that write is unconditional (no enclosing `if`/`unless`/loop/
  block/rescue/`&&`/`||`). `a || a.x` then emits just `a`, which is exactly
  Ruby's answer and avoids the union.
- `cr_recv_nilable_reader` now recognises a BARE reader call (no explicit
  receiver) of the enclosing class, mirroring the hand-written getter rule, so
  `att.analyze` in the guarded arm asserts `.not_nil!` (safe: the arm runs only
  when `att` is truthy).

## Regressions caught before landing

- The first fold used only the local's `TyKind` (any concrete non-Bool type).
  That is unsound for a local that can hold nil: three baselined PASSes
  (`test_issue_2896`, `test_poly_to_s_into_string_slot`,
  `test_tools_diff_classify`) regressed and `test_nil_time_return_narrow_logic`
  became a new DIFF. Replaced by the write proof above.
- The write proof initially ignored that the write may be conditional:
  `f = 1.5 if ARGV.size > 0; g = f || 2.5` folded to `f` and turned the
  baselined DIFF `test_or_default_never_nil` into a BUILDFAIL. The unconditional
  ancestor check restores it.

## Result

Manifest delta is 5 programs: `test_and_arm_returns_nil` BUILDFAIL→**PASS**
(byte-identical to CRuby); `test_cond_and_or_unboxed`,
`test_or_empty_container_literal_type` and `test_poly_dispatch_value_type_to_s`
were PASS and stay PASS; `test_issue_3303_paren_write_poly_shift` keeps its
BUILDFAIL status with changed emission. No baselined PASS changed status; no new
DIFF. Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,354**, BUILDFAIL 340, REFUSED 7,358.
