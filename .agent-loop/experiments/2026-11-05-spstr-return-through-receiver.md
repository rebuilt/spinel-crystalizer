# An SpStr-returning user method keeps its handle through a receiver call
(iteration 739, 2026-11-05)

## Item

STATE frontier #1, the mutable-String VALUE model's remaining call shapes
(`handle_shape_r14/r18/r20`, `share_strings_prepend_override`,
`string_array_append_value`).

## Measurement

`test_handle_shape_r20_poly_arg_alloc_gc`:

```ruby
s = +"abc"
outs = []
outs << (px.pick(s) << ("y" * 40) + i.to_s)
```

`outs` was declared `Array(String)` and the push failed with
`Array(String)#<< to be String, not SpStr`. `cr_pushed_spstr` asks
`cr_value_is_spstr` about the argument, but that walk (a) stopped at the
`ParenthesesNode`'s `StatementsNode` body and (b) never consulted
`spstr_returns` for a call WITH a receiver (`px.pick(s)`), so the chain was not
recognised as mutable.

## Change

- `cr_value_is_spstr` answers through a `StatementsNode` (its last statement).
- For a receiver call, it now asks `spstr_returns` for the resolved callee
  (`cr_callee_scope`), falling back to "every same-name scope is marked" when a
  poly receiver resolves to none — the scan's key is the method name, and the
  previous `recv < 0` test missed the qualified spelling.

No new runtime helper and no change to the scan itself (iteration 738's
fixpoint had already marked `pick`'s parameter and return).

## Result

Manifest delta 22 rows / 10 programs; all 10 re-ran with **5 new PASS** and no
PASS regression, no new DIFF:

- `test_handle_shape_r12_poly_result_used` REFUSED→**PASS**
- `test_handle_shape_r18_poly_chain_concat_one` REFUSED→**PASS**
- `test_handle_shape_r20_poly_arg_alloc_gc` BUILDFAIL→**PASS**
- `test_share_strings_prepend_override` REFUSED→**PASS**
- `test_string_array_append_value` REFUSED→**PASS**

plus `test_handle_shape_r14_poly_in_method` re-emitted at its iteration-738
PASS, `test_handle_shape_r02_poly_chain` and
`test_poly_arms_chain_receiver` held PASS, and two recorded exposures to their
real next seams: `test_handle_shape_r11_poly_mutate_alloc_arg` and
`test_paren_string_store_element_handle` REFUSED→BUILDFAIL.

Gate green (manifest PASS, inventory PASS at 32 rows with the stale `display`
row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,645 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,221**.
