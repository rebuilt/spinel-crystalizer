# A boxed Array(SpValue) keeps mutable-String handles as raw SpStr
(iteration 740, 2026-11-05)

## Item

STATE frontier #1, the remaining SpStr call shapes:
`test_paren_string_store_element_handle` REFUSED with
`Array(SpValue)#[]= to be Array(SpValue) or SpValue, not SpStr`.

## Measurement

```ruby
w = Array.new(5)
w[0] = (+"a"); w[1] = (c ? +"b" : +"x"); w[2] = (t.dup)
w.each { |e| e << "!" }
w[3] << "?"
```

emitted `w = sp_arr_new(5, SpValue.new(nil))` but the stores were plain
`w[0_i64] = SpStr.wrap("a")` (no box), and once boxed the elements failed on
`<<` with `undefined method '<<' for SpBox`. Three independent gaps:

1. `cr_recv_pin_kind` recognised `Array.new` as the boxed carrier only with
   ZERO arguments, while `Array.new(n)` is emitted `sp_arr_new(n,
   SpValue.new(nil))` too.
2. The generated `sp_box(v : SpStr)` wrapped the handle in `SpBox(SpStr)`,
   though `SpValue::Raw` already includes `SpStr` — so `sp_shovel_boxed`'s
   `r.is_a?(SpStr)` arm (which mutates in place) could never see it.
3. A boxed store used a bare `sp_box(<value>)`, so `t.dup` boxed an immutable
   String copy; the later `<<` through the box could not mutate it.

## Change

- `cr_recv_pin_kind`: `Array.new` with one argument is the boxed carrier when
  its type is not concrete (`Hash.new(default)` stays out).
- the generated `sp_box(v : SpStr)` is `SpValue.new(v)` (Raw member).
- the boxed-array store uses `cr_emit_boxed`, and `cr_emit_boxed` spells a
  `String#dup`/`#clone` as `SpStr.new(<recv>)` (through the value's
  parentheses/statements wrappers), Ruby's mutable copy.

## Result

Manifest delta 22 programs (scan-based SpStr boxes and the boxed-array
stores); all 22 re-ran PASS, the only new transition being
`test_paren_string_store_element_handle` REFUSED→**PASS**, byte-identical to
CRuby (the `t.dup` element now mutates, the shared `s` handle still does, and
`p r, s, t` agrees). No PASS regression, no new DIFF. Gate green (manifest
PASS, inventory PASS at 32 rows with the stale `display` row, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,646 / DIFF
31 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,220**.
