# Time#to_f and container Time readers use Ruby's whole-nanosecond division (2 BUILDFAIL->PASS)

## Hypothesis

Ruby computes `Time#to_f` and `Time - Time` from the WHOLE nanosecond count
divided by 1e9, so `Time.at(1790544731, 561000, :usec).to_f` is
`1790544731.5609999`, not the decimal `1790544731.561`. Crystal's emitted
`to_f` added the fraction to the seconds, and `sp_time_diff` used
`Span#total_seconds`.

`test_time_in_container` additionally failed because a Time read out of a
container took the poly `to_i`/`to_f` arms (`sp_to_i_any`/`sp_to_f_any`), whose
helpers have no Time arm, and called `eql?`, which Crystal's Time lacks.

## Experiment

Emitted and built `test_time_in_container.rb`: runtime
`undefined method 'to_i' for an instance of Time (NoMethodError)` from
`sp_to_i_any`; `test_time_to_f_nanosecond_count.rb` built but DIFFed on the two
`to_f` forms. Probes against CRuby:

```
ruby -e 'p Time.at(1790544731,561000,:usec).to_f'    # 1790544731.5609999
ruby -e 'p (1790544731561000000).to_f/1e9'           # 1790544731.5609999
crystal eval '...to_i128*1_000_000_000_i128 + nsec...' # same
```

So the fix is the whole-nanosecond formula for both the typed and the boxed
read, plus the Time arms on the boxed helpers and the `eql?` -> `==`
translation for a maybe-Time receiver with a Time argument.

## Change

- typed `Time#to_f` emits `((to_ns).to_f64 / 1_000_000_000.0)` with Int128;
- `sp_time_diff` uses the same whole-nanosecond difference;
- `sp_to_i_any`/`sp_to_f_any` gain a gated `Time` overload (`uses_to_i_time`,
  `uses_to_f_time`), set when the poly arm's receiver is `cr_expr_may_time`;
- `cr_translate_name` maps `eql?` to `==` on a maybe-Time receiver with a Time
  argument.

## Measurement

Manifest delta 7 programs, all re-run through the corpus harness:
`test_time_in_container` and `test_time_to_f_nanosecond_count`
BUILDFAIL->**PASS**; `test_issue_2865`, `test_time_at_subsecond_carry`,
`test_time_operand_type_errors` hold PASS; `test_time_cmp_nilable_operand` and
`test_time_in_container_accessors` stay BUILDFAIL at their next seams. 0 PASS
regressions, no new DIFF. `bash scripts/crystal_agent_gate.sh`: green
(inventory 32 rows; ledger agree=108 refuse=19 diverge=2).

## Conclusion

Two BUILDFAIL->PASS, no regression. HEAD: PASS **1,714** / BUILDFAIL **214** /
REFUSED 7,197.
