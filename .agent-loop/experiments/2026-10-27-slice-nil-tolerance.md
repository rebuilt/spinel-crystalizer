# 2026-10-27 — why `slice` → `[]` still answers wrongly for out-of-range

Follow-up to `2026-10-27-slice-mapping-triage.md`. The mapping was re-applied
with two additions (a `was_slice` flag forcing the nilable decision, and a
Range index accepted for `[]?`), then reverted again.

## Measurement

```sh
printf 'a = [1, 2, 3]\np a.slice(4..).nil?\np a[4..].nil?\n'
bin/spinel --target crystal /tmp/m.rb -S
# p(a[(4_i64..nil)].nil?())      <- slice: plain form, raises out of range
# p(a[(4_i64..nil)]?.nil?())     <- []   : the nil-answering form
```

So the mapping itself is right, and the Range-index nilable rule is right: the
difference is that the receiver of `.nil?` sets `g->nil_ok` only for a set of
method NAMES that are known to answer nil, and `slice` is not in that set. The
index arm therefore sees `nil_ok == 0` for a `slice` call and emits the raising
form even though the context is nil-tolerant.

## Next attempt

Add `slice` to that nil-tolerance name set (the list that contains `[]`, `at`,
`first`, `min`, `max`, `gets`, `nil?`, `inspect`, `to_s`), then re-run the 22
slice programs and require zero new DIFFs. Until then the refusal stands.

Tree reverted to `35fd0a725`; fast gate green; no counts change.
