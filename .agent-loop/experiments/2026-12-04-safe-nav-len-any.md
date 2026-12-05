# 2026-12-04 — `x&.size` / `x&.length` on a union receiver

## Hypothesis

The union `size`/`length` arm in `cr_emit_call_special` (the one that emits
`sp_len_any`) refuses every SAFE-NAV call (`!nt_safe_nav`), and the safe-nav
branch of `cr_emit_call_inner` then spells the inner call directly
(`tmp.mname(args)`). So `arr[3]&.length` on a mixed literal emitted
`arr[3_i64]?.try { |__cr_sn2| __cr_sn2.size() }`, where the block parameter's
Crystal type is the literal's union (`Object | String | Int64`); `Int64` has no
`size`, so the program failed to build although the nil arm never runs.

## Measurement

Target: `test/safe_nav_poly_dispatch.rb` (BUILDFAIL at HEAD, first and only
obstacle `p arr[3]&.length`).

After the change (the safe-nav branch selects `sp_len_any(tmp, "<ruby name>")`
for the same union predicate set the non-safe-nav arm uses):

```
bin/spinel --target crystal test/safe_nav_poly_dispatch.rb -S
p(arr[3_i64]?.try { |__cr_sn2| sp_len_any(__cr_sn2, "length") })
p(arr[1_i64]?.try { |__cr_sn3| sp_len_any(__cr_sn3, "length") })
```

`crystal build` succeeds and the output is byte-identical to CRuby:

```
HELLO
"42"
nil
5
false
flg
nil
OK
```

## Emission delta and canaries

The emission manifest changed exactly two programs:

* `test_safe_nav_poly_dispatch` BUILDFAIL -> PASS (the target);
* `test_safe_navigation_returns_nil` (baselined PASS) re-emitted because
  `maybe_hash(true)&.length` is a maybe-nil call receiver; its Hash arm answers
  the same length and it holds PASS.

A 76-program subset (every corpus file that contains `&.` and `.size`/`.length`,
plus every `test/safe_nav*` file) reports 18 PASS / 2 BUILDFAIL / 56 REFUSED
against 17 / 3 / 56 in the baseline: exactly the target's transition, 0 PASS
regressions, 0 new DIFF.

## Gate

`scripts/crystal_agent_gate.sh` green (agree=177). HEAD expects
**2,675 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 137 / REFUSED 6,307**.
No inventory row is added: the only DIFF the adopted baseline knows are the two
stale `fixable` rows, and `test_integer_conversion_of_nilable` (n265's owed
row) is still owed at the next adoption.
