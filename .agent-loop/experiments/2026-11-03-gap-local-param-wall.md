# 2026-11-03 (34) — the local gap model meets the parameter wall, and a nil-test read rule is corpus-dead (measured; no source change)

## `nested_while_shared_header` is a PARAMETER gap

The program's growth store is inside `def grow(a, n)`:

```ruby
a[a.size + j] = a[i] + j if i == 1
```

`a` is a PARAMETER. Making it `Array(T?)` needs every call site to widen (and the
`[4, 8, 9]` literal at the call to convert), which is the same caller-widening
wall `value_leaves_logic` hits — not something the local gap scan can decide on
its own. So the local gap model does not close this row.

## A nil-test read rule is corpus-dead

`test_user_eq_on_nil_slot` (`a[2] = Tag.new(4)` then `a[1] == nil`) is the local
gap shape, but its reads are nil TESTS. Adding an arm to `cr_gap_read_ok` that
tolerates `a[i] == nil` / `!= nil` / `.nil?` / `.equal?(nil)` / `.eql?(nil)` —
both at the read and one level up through its `[]` call — compiles, and
regenerating the emission manifest shows **zero** changed programs: those reads
never occur inside a gap-pinned local, so the rule never changes a spelling. A
zero-delta change is churn, so it was reverted.

The two canaries stayed green through the experiment: `or_default_never_nil` is
byte-identical to CRuby (606) and `test_user_eq_on_nil_slot` stays PASS.

## Where this leaves the local half

The local gap model needs the same caller-widening the parameter side needs
(the analyzer node flag for the element-iterator binding and a per-call-site
`Array(SpValue)`/`Array(T?)` conversion), so the two "block-parameter" rungs
(`value_leaves_logic`, `nested_while_shared_header`, `hash_nil_key_local_copy`)
are one analyzer piece, not three emitter patches.

Reverted; the tree is at HEAD.

Counts unchanged: PASS 1,525 expected / DIFF 49 / BUILDFAIL 307 / REFUSED 7,276.
