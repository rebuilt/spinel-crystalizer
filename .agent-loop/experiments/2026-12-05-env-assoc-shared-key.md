# ENV's mutable-String key surface (`test_env_assoc_argument`)

## Question

`test/env_assoc_argument.rb`:

```ruby
key = +"SPINEL_SHARE_ENV_ASSOC"
ENV[key] = "value"
pair = ENV.assoc(key)
pair[0] << "!"
p key, pair
ENV.delete("SPINEL_SHARE_ENV_ASSOC")
```

At HEAD the emitter produced

```
key = SpStr.wrap("SPINEL_SHARE_ENV_ASSOC")
sp_hash_store_any(ENV, key, "value")
pair = sp_assoc_any(ENV.to_h, key)
pair[0_i64].<<("!")
p(key, pair)
```

and Crystal rejected the store (`expected argument #1 to 'ENV.[]=' to be
String, not SpStr`). Hand-patching just the store showed the next seam:
`pair[0]` on `Array(String) | Nil`.

CRuby answers (probed):

```
"SPINEL_SHARE_ENV_ASSOC!"
["SPINEL_SHARE_ENV_ASSOC!", "value"]
```

i.e. `ENV.assoc(k)` returns the ARGUMENT object as the pair's key (the `<<`
mutates `key`) and the environment's copy as the value.

## Hand-patched discriminator

`/tmp/exp/env/p2.cr` replaced the three lines with

```
ENV[sp_env_str(key)] = "value"
pair = sp_env_assoc(key)
pair.not_nil![0_i64].<<("!")
```

plus

```crystal
def sp_env_assoc(k) : Array(SpStr)?
  v = ENV[sp_env_str(k)]?
  return nil if v.nil?
  [SpStr.wrap(k), SpStr.wrap(v)]
end
```

Result: builds, stdout byte-identical to CRuby (both lines).

## Landed change

1. The ENV `[]=` arm now also claims a store whose KEY may hold the mutable
   handle (`cr_env_key_may_spstr` = the emitter's emission-order predicate, a
   `String | SpStr` parameter, and the pre-pass local facts) and routes both
   operands through `sp_env_store` (Ruby converts the key into the environment
   and answers the VALUE object).
2. `ENV.assoc(k)` with a shared-handle key is claimed before the generic pair
   search. The analyzer's `desugar_env_enum` retargets ENV's query surface at a
   `to_h` snapshot and marks the call `env_snapshot`; the new arm emits
   `sp_env_assoc(k)`, which reads `ENV[sp_env_str(k)]?` and answers
   `[SpStr.wrap(k), SpStr.wrap(v)]` (nil on a miss). `SpStr.wrap(SpStr)` is the
   same object, so the pair's key IS the argument.
3. `cr_value_maybe_nil` reports the env-snapshot `assoc` as nilable, so a local
   bound to it is pinned into `nilable_locals` and its receiver read narrows
   through `sp_nil_recv` (Ruby's NoMethodError on the nil miss).

A plain-String key keeps the snapshot's spelling: there the pair's key would be
a frozen Ruby String and a mutation is a FrozenError the model does not carry.
`rassoc` is untouched (its shared object is the pair's VALUE and its next seam is
the same nilable pair read) and stays BUILDFAIL, as measured.

## Measurement

* Emission manifest delta: exactly `test_env_assoc_argument` (9,159 programs,
  2,852 emitted).
* 29-program ENV / `issue_3000` / `hash_nul_comparisons` run: the target
  BUILDFAIL→PASS, `test_env_as_value` and `test_env_rassoc_argument` hold
  BUILDFAIL, every other row unchanged.
* Gate green (agree=177); no new DIFF, inventory untouched.
