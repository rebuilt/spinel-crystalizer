# 2026-10-31 — an SpStr pushed into a boxed carrier is boxed (1 PASS)

## Hypothesis

`test_scan_paren_subject_kept_match` (the last exposed scan subject with a
parenthesized receiver) stopped on
`expected argument #1 to 'Array(SpValue)#<<' to be SpValue, not SpStr`:

```ruby
acc = (n += 1; [])
(n += 1; "a1b2").scan(/[a-z]/) { |m| acc << m; m << "*" }
```

Iteration 400's helper yields mutable `SpStr` match entries, but the local
`acc` is bound to an empty array literal inside a parenthesized statement
sequence. The literal emits `Array(SpValue).new`, while the push took the
generic `acc.<<(m)` path because the receiver's analyzer type is poly and the
push arm deliberately keeps an SpStr argument on the String#<< path.

## Experiment

- The emitted declaration really is `Array(SpValue)` and the push is raw
  `acc.<<(m)`.
- The boxed-push arm's `poly_arrayish` refuses an SpStr argument on purpose
  (a poly receiver could be a String). But a LOCAL bound to an empty array
  literal is certainly an array, so the ambiguity does not apply.
- `cr_local_binds_empty_array` only recognised a bare `ArrayNode` value, not
  the parenthesized sequence `(n += 1; [])`, so the new local test never fired.
- `sp_store_any`'s Array(SpValue) overload calls `sp_box(x)`, and the runtime
  had no `sp_box(v : SpStr)` overload (SpStr is not a `SpValue::Raw` member).

## Change

- `cr_local_binds_empty_array` peeks through parentheses and the tail of a
  parenthesized statement sequence.
- The push arm takes the boxed store for `local << spstr` when the local is
  bound to an empty array literal (`(local_empty_array && spstr_arg)`),
  independent of the analyzer's poly kind.
- A gated `sp_box(v : SpStr) : SpValue` (SpBox wrapper) is emitted when such a
  store happened. `SpBox(SpStr)` renders through the wrapped SpStr's
  inspect/to_s, so a Ruby String element prints as one.

## Result

Manifest delta 18 programs, all in the parenthesized-empty-array/SpStr-push
family: `test_scan_paren_subject_kept_match` BUILDFAIL→**PASS**
(byte-identical to CRuby), the previously-PASS scan accumulators stay PASS
(they now store through `sp_store_any`, which keeps `Array(SpStr)` concrete),
and the four `test_string_returned_arg_stored*`/`test_string_array_chained_push`
PASSes stay PASS. `test_mutable_str_into_str_array` was already a baselined DIFF
and keeps that status. No baselined PASS changed status; no new DIFF. Agent gate
green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,334**, BUILDFAIL 355, REFUSED 7,363. The
remaining scan exposure `scan_call_subject_mutated_in_block` needs a getter
whose body returns an SpStr ivar to join the mutator dispatch; the other two
(`scan_param_subject_*`) need an SpStr-array parameter pin.
