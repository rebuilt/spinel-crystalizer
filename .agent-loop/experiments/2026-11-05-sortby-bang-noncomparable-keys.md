# `sort_by!` through the Ruby comparator + Bool/nil in `sp_cmp_any` (landed, +1 PASS)

Date: 2026-11-05 (iteration 699).

## Frontier item

STATE's item (2): a `sort_by`/`sort_by!` whose block answers a NON-Comparable key
must route through `sp_sort_by_any` (Ruby's stable Schwartzian lowering), not
Crystal's stdlib `sort_by!`. Measured singleton:
`test_sort_by_bool_key` — `b.sort_by! { |x| false }` failed INSIDE Crystal's
`/usr/share/crystal/src/array.cr:1765` (`undefined method '<=>' for Bool`).

## What was implemented

1. `sort_by!` with a block on an Array receiver now emits
   `sp_sort_by_bang_any(recv) { … }`; the helper sorts a fresh array with
   `sp_sort_by_any` and `replace`s the receiver's contents, so the receiver's
   identity, aliases and self-answer all hold. (Ruby's `sort_by` is STABLE;
   Crystal's stdlib `sort_by!` is not — the lowering is also more faithful.)
2. `sp_cmp_any` gained the Bool and two-nil arms: `Bool <=> Bool` is
   `0` for equal values and the cmp_failed ArgumentError otherwise (Ruby's
   Object#<=>), and `nil <=> nil` is 0. `sp_cmp_user` now renders the RIGHT
   operand by inspect for `true`/`false`/`nil` too (Ruby's cmp_failed does).
3. `cr_emit_binop_call`: a Bool-pair `<=>` in VALUE position emits
   `(recv == arg ? 0 : nil)` (`p(false <=> false)` was a native-call build
   error; Ruby's rule is Object#<=>).

## CRuby probes (oracle)

`[false,false].sort` → `[false,false]`; `[true,false].sort` →
ArgumentError "comparison of TrueClass with false failed"; `[nil,nil].sort`
works; `false <=> false` → 0, `false <=> nil` → nil,
`[1,false].sort` → "comparison of Integer with false failed",
`[1,nil].sort` → "comparison of Integer with nil failed".

## Result

`test_sort_by_bool_key` BUILDFAIL→**PASS**, byte-identical to CRuby. Manifest
delta: 40 programs (the `sp_cmp_any`/`sp_cmp_user` prelude shape plus the
`sort_by!` route). A targeted 40-program corpus run reports 36 PASS / 4
BUILDFAIL, and the only status change against the baseline is the target
(BUILDFAIL→PASS); **0 PASS regressions**.

## Measured residual (recorded, not fixed)

Crystal's `sort` invokes the comparator in the opposite argument order from
CRuby's for a two-element receiver, so an INCOMPARABLE pair's error message
names the operands in the reverse order (probe: CRuby
"comparison of TrueClass with false failed" vs ours
"comparison of FalseClass with true failed"). That is the sort
implementation's comparison order, not the comparator's semantics; no corpus
program prints such a message through the new arms, and the pre-existing
numeric/string mismatch messages had the same property.
