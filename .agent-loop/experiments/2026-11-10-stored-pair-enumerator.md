# The stored blockless pair enumerator (`e = arr.each_with_index; e.next`)

Item: STATE `## NEXT` after iteration 882 — iteration 882's recorded
REFUSED→BUILDFAIL exposure `test_struct_each_with_index_blockless`, whose only
remaining obstacle is `e = pr.each_with_index` followed by `e.next`.

## Hypothesis

Ruby's blockless `each_with_index` answers a materialized Enumerator with the
external-iteration surface (`next`/`peek`/`rewind`) and the whole-pair `size`.
The emitter's blockless `each_with_index` arm always materialized an
`Array(Tuple(elem, Int32))` (`.each_with_index().to_a`), which has no `next`, so
the stored value was a build error.

## Command / result

```sh
cat > p.rb <<'EOF'
f = [1, 2].each_with_index
p f.class
p f.next
p f.peek
p f.next
f.rewind
p f.next
p f.to_a
p f.size
EOF
bin/spinel --target crystal p.rb -S
```

Before: `f = [1_i64, 2_i64].each_with_index().to_a` — `.next` is a build error.
The analyzer desugars the Struct form too (`pr.each_with_index` becomes
`pr.to_a().each_with_index`), so both shapes reach the same arm.

## Change measured

In the blockless `each_with_index` arm (array receiver), a VALUE use that is not
another call's receiver (`g->cur_ctx.value && !chain_recv`, the same split
`cr_emit_with_index_chain` uses) emits
`Enumerator.new(<recv>.each_with_index.map { |e, i| [e, i.to_i64] }.to_a)`;
a chain keeps the Array materialization the pair chains consume.

Manifest delta: **exactly one program** (`test_struct_each_with_index_blockless`)
— no other emitted program has a value-position blockless `each_with_index`.

Verified byte-identical on the probe above and on the target; then re-ran every
`each_with_index`/`.next`-named program (below) with 0 regressions.

## Conclusion

Landed. One BUILDFAIL→PASS.
