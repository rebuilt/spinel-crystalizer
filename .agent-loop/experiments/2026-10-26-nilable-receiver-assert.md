# 2026-10-26 — nilable receiver slots assert only where Ruby would fail

- Date: 2026-10-26 (driver iteration 27 / loop 68)
- Items: `test_forward_call_param_type_inference` (`@arr.size` with a nilable
  ivar declaration) and `test_regexp_match_data` (`match` result).
- Hypothesis: the analyzer types both reads concretely, while the emitted slot is
  nilable (an ivar with no initialize assignment; Crystal's `String#match`
  answers `MatchData?`). In a receiver position that would fail on nil in Ruby,
  `.not_nil!` reproduces the failure and keeps the concrete type; in a
  nil-tolerant position it must not be added.

## Change

- `cr_emit_recv` captures the receiver position's `nil_ok` BEFORE
  `cr_emit_expr` (which clears it) and appends `.not_nil!` when the position is
  nil-intolerant and the read is one of:
  - an ivar whose DECLARATION is nilable while the analyzer type is concrete
    (recorded in `nilable_ivars` while the class declaration is emitted), or
  - a local bound to a maybe-nil call (`String#match` without a block,
    `gets`, `fetch`) with a concrete analyzer type (recorded in
    `nilable_locals` at the first binding).
- The safe-navigation path sets `nil_ok` around its receiver: `x&.m` tolerates nil
  by definition. Without this, `test_safe_nav_typed_receiver` went PASS→DIFF (its
  `@combat&.sprites` asserted the nilable ivar and raised at the dead player).
  This was caught by the 13-program changed subset and fixed before landing.
- `cr_value_maybe_nil` does not require `cr_map_type` to spell the analyzer kind
  (TY_MATCHDATA has no Crystal type name); it only excludes UNKNOWN/POLY/NIL.

## Result

```
test_forward_call_param_type_inference  BUILDFAIL -> PASS
test_regexp_match_data                  BUILDFAIL -> PASS
```

Manifest changed for 13 programs; all re-run: 7 baselined PASSes stay PASS, the
2 gains are the targets, and 4 stay BUILDFAIL. One regression
(`test_safe_nav_typed_receiver`) was found and fixed inside the iteration.
Expected corpus: **PASS 907, DIFF 72, BUILDFAIL 355, REFUSED 6,603**.
