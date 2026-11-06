# A Hash#merge conflict block that widens the value type (iteration 732,
2026-11-05)

## Item

STATE frontier #1: the boxed merge-block value model
(`test_hash_merge_block_value_widens_user_merge`).

## Measurement

```
crystal build p.cr
=> Error: expected block to return V | W, not String
```

Crystal's `Hash#merge(other) { |k, old, new| }` requires the block's answer to
be `V | W`, and its stdlib wrapper cannot even express `V != W`
(`hash.merge!(other) { |k,v1,v2| yield k,v1,v2 }` fails when v1 : V and
v2 : W). Ruby widens the result hash to whatever the block answers.
`{"a"=>1}.merge({"a"=>2}) { |k,o,n| "s#{o+n}" }` is `{"a"=>"s3"}` in CRuby.

## Experiment

Hand-patched the emitted file with:

```crystal
def sp_hash_merge_any(h : Hash(K, V), other : Hash(K, W),
                      &block : (K, V, W) -> R) : Hash(SpValue, SpValue)
                      forall K, V, W, R
  r = Hash(SpValue, SpValue).new
  h.each { |k, v| r[sp_box(k)] = sp_box(v) }
  other.each do |k, w|
    kb = sp_box(k)
    if h.has_key?(k)
      r[kb] = sp_box(block.call(k, h[k], w))
    else
      r[kb] = sp_box(w)
    end
  end
  r
end
```

`block.call(k, h[k], w)` passes the receiver's typed value and the argument's
typed value, so the user block keeps exactly the types the analyzer gave it
(`o : Int64`, `n : String`), and the result is a boxed Hash whose inspect
renders Ruby's widened hash. Byte-identical to CRuby for all three merges in
the test (String answer, different value kinds, an Array answer).

## Change

`cr_emit_call_special` routes a one-argument `Hash#merge` with a block through
`sp_hash_merge_any` only when the concrete receiver/argument hash kinds
disagree, or the block tail's type is a third kind — the exact shapes Crystal
rejects. A same-kind merge with a same-kind block keeps the native spelling, so
every currently building program keeps its emission. The helper is emitted
behind `uses_hash_merge_any` (the conditional prelude), so no other program's
text changes.

## Result

Manifest delta exactly ONE program: `test_hash_merge_block_value_widens_user_merge`
**BUILDFAIL→PASS**, byte-identical to CRuby; no other emitted program, no
PASS regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32
rows with the one stale `display` row, ledger agree=108 refuse=19 diverge=2).
Counts at HEAD expected: **PASS 1,631 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 265 /
REFUSED 7,230**.
