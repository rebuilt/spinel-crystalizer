# n273 — a push into a `.tap` block parameter bound to the boxed empty array

Target: `test/issue_3200.rb` (BUILDFAIL at HEAD; key
`test_issue_3200`, status BUILDFAIL in the 2,672 baseline).

## Re-survey

`scripts/crystal_buildfail_survey.sh` over `.agent-loop/corpus/20261204-211355`
(the newest complete run) reported the largest first-error cluster as the
already-closed n269 `Hash(…)#[]= … SpStr` pair; every remaining cluster is a
singleton. The handoff's proposed local twin of n272 (a local `h = {}` whose
`h[k] = <maybe-nil call>` is rejected) was measured and does NOT appear as a
corpus failure: the analyzer widens a local that stores a maybe-nil value to a
poly hash (`Hash(SpValue, SpValue)`), so `puts h[k].inspect` already agrees with
CRuby. The re-survey is therefore a long tail; this rung is the cheapest
measurable singleton in it.

## Measurement

`test/issue_3200` builds a fresh `[]` and taps it:

```ruby
[].tap do |result|
  result << values.map { _1 }.join(", ")
end.join(" ")
```

The emitter spells the empty literal `Array(SpValue).new`, so its `.tap` block
parameter `result` is an `Array(SpValue)` at run time, but the push arm's
`cr_recv_pin_kind(result)` did not recognise the parameter and emitted a raw
`result.<<(<String>)`, which Crystal rejects:

```
Error: expected argument #1 to 'Array(SpValue)#<<' to be SpValue, not String
```

Hand-patching the emitted line to `result.<<(sp_box(...))` builds and prints
`ok`, byte-identical to CRuby. So the whole program is that one boxing site.

## Change

`cr_recv_is_tap_boxed_param` recognises a read of the `.tap` block's first
parameter when the tap receiver is an EMPTY array literal the emitter spells in
the boxed carrier (no concrete analyzer type, the same test the push arm already
applies to a direct empty literal) or a local already pinned into
`poly_arrays`. `cr_recv_pin_kind` returns 1 for it, so the existing push arm
boxes the pushed value (`sp_box`) exactly as it does for a pinned local.

## Result

**1 BUILDFAIL→PASS** byte-identically to CRuby. The emission manifest delta is
exactly that one program, so no other verdict can move. A 69-program targeted
run over every `test/*.rb` that mentions `.tap` plus the target is 18 PASS / 2
DIFF / 1 BUILDFAIL / 48 REFUSED with the target the only transition, 0 PASS
regressions, 0 new DIFF. Gate green (agree=177), inventory clean.

Counts expected at HEAD: **2,682 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 130 /
REFUSED 6,307** (2,852 emitted of 9,159). The adopted baseline is still
2,672/39; the two stale `fixable` rows and n265's owed
`test_integer_conversion_of_nilable` row stay owed to the next adoption.
