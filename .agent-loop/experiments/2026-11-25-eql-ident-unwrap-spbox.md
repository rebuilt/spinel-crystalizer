# 2026-11-25 (iteration 65): unwrap the `SpBox` in the boxed EQUALITY seams (item A)

## Question

n94 landed the `SpBox` hop for `sp_cmp_any` (the `<=>`/`==`/`!=` family).
`sp_eql` (gated `uses_eql`) and the generic `sp_ident` (gated `uses_ident`)
read `SpValue#raw` and stop short of the `SpBox` a CONTAINER keeps inside it
(`sp_box(v : Array(T))` is `SpValue.new(SpBox.new(v))`; a scalar box has no
SpBox). Does a container box actually reach those helpers, and does the hop
change an answer?

## Step 1 — census over the emitted set (`.agent-loop/corpus/20261125-054408/work`)

- 106 emitted programs define `sp_eql(a, b)` and/or `sp_ident(a, b)`
  (39 with the `eql?` helper, 70 with the generic `ident`, 3 with the
  `sp_ident(a : SpValue, b)` frozen-error overload).
- No emitted program hands an expression the emitter types as an `SpValue`
  (a poly-ivar read or a `: SpValue` method call) to either helper: a scan of
  every call site against each file's SpValue-typed ivars and methods returns
  ZERO hits. The `equal?` arm at `src/codegen_crystal.c:35489` is the only
  call site that lets a boxed value in (`cr_node_is_spvalue(g, recv)`), and
  every `sp_eql` arm refuses one.
- 67 call sites pass an INDEX READ or a helper call as an operand; in each of
  them the boxed element is a String/SpStr/Int (no `SpBox`), so no corpus
  program shows the divergence today. The census therefore predicts **zero
  status changes** for the fix, and the fix is a latent-divergence closure
  (the precedent is n99's `sp_puts` SpStr arm).

## Step 2 — the discriminating program (hand-patch of the emitted file)

```ruby
def mklist(n)
  [n, n + 1]
end
kept = []
x = mklist(1)
kept << x          # sp_box(x) -> SpValue(SpBox(Array(Int64)))
kept << :tag
p kept[0].equal?(x)   # the emitter's equal? arm allows a boxed receiver
```

`bin/spinel --target crystal b.rb -S > b.cr` emits `p(sp_ident(kept[0_i64]?, x))`.

| | `kept[0].equal?(x)` |
|---|---|
| CRuby 4.0.9 | `true` |
| emitted `.cr`, built | **`false`** |
| hand-patched `.cr` | `true` |

The patch is n94's rule verbatim, one unconditional unwrap per side above the
dispatch:

```crystal
a = a.raw if a.is_a?(SpValue)
b = b.raw if b.is_a?(SpValue)
a = a.val if a.is_a?(SpBox)
b = b.val if b.is_a?(SpBox)
```

replacing the old pair test (`if a.is_a?(SpValue) && !b.is_a?(SpValue)`).
The pair test cannot express that a slot read answers the box while the
expression that overwrote it answers the bare container — the same asymmetry
n94 measured for `sp_cmp_any` — and after `a.raw` it compared
`SpBox#same?(Array)`, which is false for the object Ruby says is identical.

## What the probe also showed (NOT this item)

* `kept[0].eql?(x)` does not reach `sp_eql` at all: it goes to the boxed
  method dispatch and raises `undefined method 'eql?' for an instance of
  SpBox(Array(Int64))` — the parked `sp_box_send` dispatch model.
* `kept.eql?(other)` (the boxed CARRIER as receiver) emits Crystal's native
  `kept.eql?(other)`, which does not compile — the `eql?` call-site arm does
  not claim a `TY_POLY_ARRAY` receiver. Separate item.
* `kept[0] == x` emits the native `kept[0_i64]? == x` and answers false where
  Ruby answers true — an EMISSION-side gap (the arm does not route the pair
  through `sp_cmp_nil_any`), not a missing hop inside a helper. Separate item.

## Conclusion

Land the hop in both helpers: `sp_ident`'s generic (measured divergence above)
and `sp_eql`'s generic, whose box can only arrive through its own recursion
(`sp_eql(a[i], b[i])` over a boxed carrier, `sp_uniq_eql`, `sp_hash_slice`/
`sp_hash_except`), where `a == b` on two `SpValue`s compares `SpBox` identity
and answers false for content-equal containers. After the hop, an unwrapped
ARRAY pair lands in `a == b` (Crystal's element-wise `==`), which is not
Ruby's class-strict element-wise `eql?`, so the element-wise loop moves to a
shared `sp_eql_arr` that both the generic's new Array arm and the typed
overload call — one implementation, no duplication.

Spelling: `x.val if x.is_a?(SpBox)` rather than `sp_dig_step`'s
`responds_to?(:val)`. `is_a?` is the real type test; `responds_to?(:val)`
would also match any program class that happens to answer a `val` method and
silently replace the value with that method's result.

## Landed measurement (phase n95)

Both helper edits landed as phase n95. Manifest delta exactly 106 rows — exactly
the programs that emit `sp_eql(a : SpValue, …)` or `sp_ident(a : SpValue, …)` —
totals unchanged (2,408 emitted / 9,159), and all 106 were re-run through
`scripts/crystal_corpus.sh`: **97 PASS → PASS, 8 BUILDFAIL → BUILDFAIL, 1 DIFF →
DIFF: 0 transitions, 0 PASS regressions**, exactly what the census predicted.
The full gate is green (`agree=132 refuse=17 diverge=0`). The corpus's own
boxed-equality tests (`test_boxed_string_eql`,
`test_boxed_eql_heterogeneous_array`) hand a Symbol to the helper, which lands in
the `obj` arm — so no program reaches the fixed path today: this closes a latent
divergence, it does not add a PASS.

## The three seams this did NOT reach (each a different home)

1. `kept[0].eql?(x)` reaches `sp_box_send`, whose catch-all raises
   `undefined method 'eql?' for an instance of SpBox(Array(Int64))` — needs an
   `eql?` arm in the boxed-name dispatch, not a helper hop.
2. `kept.eql?(other)` on the boxed carrier emits Crystal's native
   `SpValue#eql?` and does not build (`expected argument not to be Nil`) — the
   emitter's `eql?` arm has to route a boxed carrier through `sp_eql`.
3. `kept[0] == x` emits the native `SpValue == Array`, false where Ruby is true —
   an emission-side arm gap (the `==` of a boxed read must go through `sp_eql`).
