# 2026-11-01 — a union `<<` receiver: overload dispatch does not rescue it (reverted)

`test_append_hash_literal_through_untyped_index` and
`test_hash_each_value_into_mutable_string_param` emit
`sp_shovel_any(Array(SpValue) | String, hash)`. I tried adding gated
`sp_shovel_any` overloads for `SpStr`, `String` and `Nil`, and then a universal
`sp_shovel_any(a, v)` with a `case a` over `Array(SpValue)`/`SpStr`.

Result: Crystal instantiates the GENERIC `sp_shovel_any(a : Array(T), v : T)`
with `T = SpValue | Hash` (unifying the array element with the argument), so its
body `a << v` fails on `Array(SpValue)#<< Hash`. Moving the universal fallback
before the call does not change the choice; an isolated `Array(SpV) | String`
variable with the same overloads compiles, so the real union's interaction with
the runtime's `SpValue` overload set is the difference.

Conclusion: the emitter must split the union at the CALL SITE
(`case recv when Array(SpValue) ... when String ...`) rather than rely on
overload resolution. Reverted; the two programs remain BUILDFAIL.
