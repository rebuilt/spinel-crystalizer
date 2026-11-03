# 2026-11-03 — a one-parameter Hash block sees the pair Array (1 DIFF→PASS)

## Item

`test_issue_2873` differed on one line:

```ruby
h = { "x" => 1, "y" => 2 }
p h.map { |pair| pair.inspect }     # CRuby ["[\"x\", 1]", "[\"y\", 2]"]
```

Ruby's Hash iterators yield ONE `[key, value]` Array per step, so a
single-parameter block holds that Array; Crystal yields a `{key, value}` Tuple,
whose `inspect` renders `{"x", 1}`.

## Measured first

The emitter bound the parameter directly to the Tuple
(`h.map() do |pair| pair.inspect() end`), and the two-parameter form (`|k, v|`)
already auto-splats correctly — only the ONE-parameter shape was wrong.

## Landed

In `cr_emit_block`, a block with exactly ONE required parameter over a HASH
receiver of a pair-yielding iterator (`each`, `map`/`collect`, `select`/`filter`,
`reject`, `each_pair`, `sort_by`, `min_by`, `max_by`, `filter_map`) is bound as a
destructured Tuple and rebuilt as the Array at the top of the body:

```crystal
h.map() do |__spk0, __spv1|
  pair = [__spk0, __spv1]
  pair.inspect()
end
```

The `splat`/`widen_block` forms keep their own paths, and `each_value`/`each_key`
(which yield values, not pairs) are excluded by the method list.

## Measured

Manifest delta is exactly ONE program. Through the corpus harness
`test_issue_2873` goes **DIFF→PASS** (byte-identical to CRuby); the co-checked
hash-block programs keep their statuses (`hash_each_next` PASS,
`poly_each_mutating_block` PASS, `hash_each_store_beside_appending_aset`
BUILDFAIL). Its inventory row is owed to the next adoption.

## Residual

A one-parameter block over a hash ALSO reached through a poly/unknown receiver
(the pair kind unknown statically) keeps the old spelling; no corpus program
needs it today.
