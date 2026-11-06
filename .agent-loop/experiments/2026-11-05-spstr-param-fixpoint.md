# The SpStr parameter-marking loop really iterates to a fixpoint (iteration 738,
2026-11-05)

## Item

STATE frontier #1, the mutable-String VALUE model: the call-site marking that
widens a `String` parameter receiving a mutable handle.

## Measurement

The same class of failure as last iteration's parenthesised-value fix:
`test_handle_shape_r14_poly_in_method` has

```ruby
class PA; def pick(t) = t; end
def bump(px, s) = px.pick(s) << "!"
bump(PA.new, +"x")
```

`bump`'s `s` is widened to `String | SpStr`, but `PA#pick`'s `t` stayed
`String`: the call-site marking loop in `cr_scan_spstr_params` documents a
FIXPOINT ("a parameter that only FORWARDS the buffer is marked one round after
the parameter it forwards to") but was written `for (pass = 0; pass < 1;
pass++)` with `pass_changed` declared inside the body — it ran exactly once,
so a call scanned before the call that marks its argument's local never saw
the mark.

## Change

`pass < 8` (the loop already breaks on an unchanged pass). One loop bound; no
new logic.

## Result

Manifest delta exactly 2 programs, both gains, byte-identical to CRuby:

- `test_handle_shape_r14_poly_in_method` BUILDFAIL→**PASS**
- `test_string_identity_return_param` REFUSED→**PASS**

No PASS regression, no new DIFF, no emitted program lost. Gate green (manifest
PASS, inventory PASS at 32 rows with the stale `display` row, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,640 / DIFF
31 / EXITDIFF 2 / BUILDFAIL 258 / REFUSED 7,228**.
