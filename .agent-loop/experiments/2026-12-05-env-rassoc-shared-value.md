# ENV's mutable-String value surface (`test_env_rassoc_argument`)

## Question

`test/env_rassoc_argument.rb`:

```ruby
value = +"SPINEL_SHARE_ENV_RASSOC_VALUE"
ENV["SPINEL_SHARE_ENV_RASSOC"] = value
pair = ENV.rassoc(value)
pair[1] << "!"
p value, pair
ENV.delete("SPINEL_SHARE_ENV_RASSOC")
```

At HEAD the emitter produced

```
value = SpStr.wrap("SPINEL_SHARE_ENV_RASSOC_VALUE")
sp_env_store("SPINEL_SHARE_ENV_RASSOC", value)
pair = sp_rassoc_any(ENV.to_h, value)
pair[1_i64].<<("!")
```

Crystal rejected the read (`pair` is `Array(String) | Nil`, and the snapshot's
pair holds fresh Strings anyway).

CRuby answers (probed):

```
"SPINEL_SHARE_ENV_RASSOC_VALUE!"
["SPINEL_SHARE_ENV_RASSOC", "SPINEL_SHARE_ENV_RASSOC_VALUE!"]
```

i.e. `ENV.rassoc(v)` returns the ARGUMENT object as the pair's VALUE (the `<<`
mutates `value`) and the environment's own key as the first element.

## Hand-patched discriminator

`/tmp/exp/envr/prog3.cr` (the HEAD emission) replaced the two lines with

```
pair = sp_env_rassoc(value)
sp_nil_recv(pair, "[]")[1_i64].<<("!")
```

plus (with the `NoMethodError` reopen from the assoc sibling)

```crystal
def sp_env_rassoc(v) : Array(SpStr)?
  s = sp_env_str(v)
  ENV.each do |k, val|
    if val == s
      return [SpStr.wrap(k), SpStr.wrap(v)]
    end
  end
  nil
end
```

Result: builds, stdout byte-identical to CRuby (both lines).

## Landed change

1. A new gated arm before the generic Array/Hash pair search: `ENV.rassoc(v)` on
   the analyzer's `env_snapshot` call, with a value that may hold the mutable
   handle (`cr_env_key_may_spstr`, the same predicate the assoc arm uses), emits
   `sp_env_rassoc(v)`.
2. The helper walks `ENV.each` comparing each entry's value with
   `sp_env_str(v)`, and answers `[SpStr.wrap(k), SpStr.wrap(v)]` — since
   `SpStr.wrap(SpStr)` is the same object, the pair's value IS the argument —
   nil on a miss.
3. `cr_value_maybe_nil` reports the env-snapshot `rassoc` as nilable (the same
   pin the assoc arm has), so a local bound to the pair is pinned into
   `nilable_locals` and its receiver read narrows through `sp_nil_recv`.

A plain-String value keeps the snapshot's spelling, exactly as the assoc arm
leaves a plain-String key.

## Measurement

* Emission manifest delta: exactly `test_env_rassoc_argument` (9,159 programs,
  2,852 emitted).
* 90-program ENV subset: 13 PASS / 1 BUILDFAIL / 76 REFUSED against the
  baseline's 11 / 3 / 76 — the two moves are the target and n274's
  `test_env_assoc_argument`, both BUILDFAIL→PASS; `test_env_as_value` holds its
  BUILDFAIL, 0 PASS regressions, 0 new DIFF.
* Gate green (agree=177); no new DIFF, inventory untouched.
