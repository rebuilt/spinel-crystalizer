# 2026-11-17 — Regexp#freeze on an immutable Regexp value

## Hypothesis

The frozen-container refusal census (iteration 5, item n3) restricted to
`*frozen*`/`*freeze*` programs (534 programs, `scripts/crystal_obstacle_survey.sh`)
reports two clean sole-obstacle buckets:

| bucket | first | only |
|---|---|---|
| `Crystal has no freeze; a Hash is not frozen at runtime` | 10 | 4 |
| `Crystal has no freeze` (the `TY_REGEX` table row) | 5 | 4 |
| `Crystal's Object has no such method` (freeze symptom of a refused container scan) | 5 | 5 |

The four sole-obstacle `Crystal has no freeze` programs are all
`/<pat>/.freeze` on a REGEXP literal, used read-only
(`test/gsub_with_hash_replacement`, `test/poly_gsub_str_str_hash`,
`test/regex_namespaced_const`, `test/regex_pattern_through_a_name`).

A Regexp has no mutator in Ruby, so `freeze` on it is observable only through
`frozen?` (and through `dup` answering an unfrozen copy). Ruby 4.0.9:

```
$ ruby -e 'p /a/.frozen?; r=/a/; p r.freeze.equal?(r); p Regexp.new("a").frozen?'
true
true
false
```

`freeze` answers the receiver itself. The backend refuses `frozen?` on a
`TY_REGEX` receiver through the `cr_missing_method` "gone" table, so the only
observable route an emitted no-op could get wrong is already a hard refusal.

## Experiment

Remove the `{ TY_REGEX, "freeze", "Crystal has no freeze" }` table row in
`cr_missing_method` and let the existing immutable-freeze no-op arm in
`cr_emit_call_special` accept `TY_REGEX` (emitting the receiver unchanged, like
Integer/Float/Symbol), then re-emit and build all four programs.

## Result

Manifest delta: **exactly 5 modified rows, 2,169 emitted either way** —
`test_gsub_with_hash_replacement`, `test_regex_const_freeze`,
`test_regex_namespaced_const`, `test_regex_pattern_through_a_name` REFUSED→PASS
and `test_poly_gsub_str_str_hash` REFUSED→BUILDFAIL. The last one's first
refusal was hiding a `gsub` on a `(Int64 | String)` receiver
(`undefined method 'gsub' for Int64 (compile-time type is (Int64 | String))`),
which is the parked emitted-union member list, not this rung.

A targeted 4-program corpus run read 3 PASS / 1 BUILDFAIL (against 4 REFUSED);
the fifth changed program (`test_regex_const_freeze`) re-ran PASS separately.
`test/crystal_agent_gate.sh` green (build, refusal gate, manifest, inventory,
ledger agree=118 refuse=17 diverge=0); 0 PASS regressions in the baseline.

Conclusion: the rung is exact. The Hash half of the census
(`Crystal has no freeze; a Hash is not frozen at runtime`, 10 first / 4 sole)
is the next item; its first measured obstacle is that `cr_scan_container_freeze`
vetoes on a PROGRAM-WIDE `unchecked` flag, so an unrelated container `[]=`
anywhere refuses every container freeze.

