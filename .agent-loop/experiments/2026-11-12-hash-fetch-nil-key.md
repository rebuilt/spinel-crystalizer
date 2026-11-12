# `Hash#fetch`/`#dig` with a nil or foreign key

Target: `test/hash_fetch_dig_nil_int_key` (BUILDFAIL at HEAD).

## Measured at HEAD

The first build error is our own helper, not the stdlib:

```
def sp_hash_fetch(h : Hash(K, V), k : K) : V forall K, V
...
p(sp_hash_fetch(h, ni(2_i64)), sp_hash_fetch(s, ni(1_i64)))
Error: expected argument #2 to 'sp_hash_fetch' to be Int64, not (Int64 | Nil)
```

`ni(x) = x > 0 ? x : nil` is typed `TY_INT` by the analyzer, so the emitter
takes the scalar-key arm, but the emitted Crystal expression is `Int64?`.

Probed Crystal's own `Hash#fetch` on a `Hash(Int64, Int64)`: it accepts an
`Int32?` key and answers the block/default on a miss. So the typed-Hash
limitation is only in OUR helpers (`k : K`) and in `Hash#[]`/`#[]?`, which do
require `K`.

The program's second half (`[2, "a", nil].each { |k| h.fetch(k) }`) was emitted
as `h[k]` (a non-scalar key keeps the plain read), which raises Crystal's own
`Missing hash key` text instead of Ruby's `key not found: <inspect>`.

`e.receiver` on an ordinary `rescue KeyError => e` variable also had no method:
the `sp_receiver` property was only emitted for the rescue-VALUE local shape
(iteration 907), so the program stopped on `undefined method 'receiver'`.

## Hand-patched experiment

Hand-patched `prog.cr` with:

```crystal
def sp_hash_key_field(k)   # the KeyError#key carry field
  ... String|Int|Float|Symbol|Bool or nil
end
def sp_hash_key_eq(a, b)   # Ruby's Hash key protocol: integers by value
  if a.is_a?(Int)
    return b.is_a?(Int) ? a.to_i64 == b.to_i64 : false
  end
  if a.is_a?(Float)
    return b.is_a?(Float) ? a == b : false
  end
  a == b
end
def sp_hash_key_find(h : Hash(K, V), k) : K? forall K, V
  return k if k.is_a?(K) && h.has_key?(k)
  h.each_key do |hk|
    return hk if sp_hash_key_eq(hk, k)
  end
  nil
end
def sp_hash_fetch_any(h : Hash(K, V), k) : V forall K, V  # fetch, no default
def sp_hash_fetch_any(h : Hash(SpValue, SpValue), k) : SpValue
def sp_hash_fetch_d(h : Hash(K, V), k, d : D) : V | D      # fetch, default
def sp_hash_dig_at(h : Hash(K, V), k) : V?                 # dig
```

and the `KeyError#receiver` property in the reopen: the whole program's stdout
is then byte-identical to CRuby (`diff` empty).

Key details:

- The key comparison must go through `sp_hash_key_find`: a `Hash(Int64, …)`
  cannot be indexed with an `Int32?`, but Ruby compares integers by VALUE, so
  `{1 => 10}[[1, 2].index(2)]` (an Int32) must find the entry. Crystal's `==`
  would also say `1 == 1.0`, which Ruby's Hash key protocol does not, hence the
  explicit Int/Float split.
- `e.key` for a String key "a" is carried (`sp_key_field`), nil for nil.
- `e.receiver` is the whole hash, boxed through the existing `sp_box(h)`.
- The `KeyError` message renders `k.inspect`, matching `nil` and `"a"`.

## Emitter change

- New gated helpers `sp_hash_fetch_any` / `sp_hash_fetch_d` /
  `sp_hash_dig_at` plus `sp_hash_key_eq`/`sp_hash_key_find`, claimed by
  `cr_hash_key_needs_any()`: a typed (non-boxed) Hash receiver whose key
  expression may answer nil (`cr_call_may_nil`) or whose analyzer kind is not
  the receiver's key kind.
- `Hash#dig` claims only the ONE-key form: a longer walk hands each
  intermediate value to `sp_dig_step`, whose static type is not the receiver's
  (the first attempt that changed `sp_dig_step`'s Hash arm broke four baselined
  PASSes on a union of Hash types — reverted).
- The `KeyError#receiver` property is emitted whenever the program uses the
  KeyError reopen AND contains a zero-argument `receiver` call.

## Result

Manifest delta exactly 16 programs (every `.fetch`/`.dig` user whose key shape
is claimed, plus the KeyError-receiver users); all 16 re-ran:
`test_hash_fetch_dig_nil_int_key` BUILDFAIL→**PASS**, every other program held
its baseline status (0 regressions, 0 new DIFF).
