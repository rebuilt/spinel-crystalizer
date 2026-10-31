# `to_h` on a nilable poly receiver is refused by name (iteration 344)

## Finding

`test_to_h_on_boxed_hash` BUILDFAILs on `undefined method 'to_h' for Nil`: the
poly `to_h` dispatch

```crystal
(case __sp_th0 = opts
 when Array then sp_to_h(__sp_th0)
 when SpValue then sp_to_h(__sp_th0)
 else __sp_th0.to_h
 end)
```

has no nil arm, and `opts` is a parameter with a `{}` default that a call site
omits (so the analyzer marks it nilable).

## Experiment

Adding `when Nil then Hash(SpValue, SpValue).new` compiles the dispatch, but the
arms already answer TWO different Hash types — `sp_to_h` returns
`Hash(SpValue, SpValue)` while a Hash receiver keeps its own `Hash(String,
String)` — so the nil arm widens the result past the following `.merge`
("expected argument #1 to 'Hash(String, String)#merge' to be
Hash(SpValue, SpValue), not (Hash(SpValue, SpValue) | Hash(String, String))").
Unifying the arms is the parked poly-hash model (a `sp_to_h(Hash)` boxing
overload moves the prelude of every `to_h` user).

## Change

A named refusal for exactly this shape: a nilable poly receiver in the `to_h`
dispatch.

## Result

Manifest delta is exactly one program: `test_to_h_on_boxed_hash`
BUILDFAIL→**REFUSED**. BUILDFAIL 323→322, REFUSED 6,305→6,306, PASS/DIFF
unchanged. Expected at HEAD: **PASS 1,243**, DIFF 66, BUILDFAIL 322,
REFUSED 6,306.
