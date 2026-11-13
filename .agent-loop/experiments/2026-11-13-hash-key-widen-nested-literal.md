# 2026-11-13 — a String/Integer KEY stored into a Symbol-keyed hash literal

Iteration 23 of the resumed loop. Item: the two-program BUILDFAIL cluster
`expected argument #1 to 'Hash(Symbol, String)#[]=' to be Symbol, not String`
over run `20261113-063513`.

## Hypothesis

Both programs already route the store through `sp_hash_store_any` (the analyzer
widened the receiver), but the CALLER's nested hash literal keeps its concrete
`Hash(Symbol, V)` spelling, so the helper's generic arm (`hh[k] = v`) cannot type
check. Marking the nested literal as the existing boxed carrier
`Hash(SpValue, SpValue)` (what `cr_mark_hash_box` emits) should be enough for
the smaller program.

## Commands and results

```
bin/spinel --target crystal test/nested_hash_param_store_other_key.rb -S > p2.cr
# hand-patch the three nested literals:
#   b  = { :attrs => { sp_box(:x) => sp_box("1") } }
#   d1 = { :meta  => { sp_box(:k) => sp_box(:v) } }
#   d2 = { :meta  => { sp_box(:j) => sp_box(:w) } }
crystal build --release -o p2.bin p2.cr   # rc 0
./p2.bin | diff -u test/nested_hash_param_store_other_key.rb.expected -   # identical
```

Program 1 (`test_hash_store_via_local_from_param_element`) is a MULTI-SEAM
program. Its key stores are the same shape (`r = block[:attrs].dup; r["y"] = "2"`,
`r = block.fetch(:attrs); r["n"] = 3`), but after hand-patching the inner
literals it still stops on two further runs:

1. `eff`'s outer literal mixes a Symbol value and the inner Hash
   (`{type: :at, attrs: {...}}`), so `block[:attrs]` is a UNION
   (`Hash(SpValue, SpValue) | Symbol`) and `sp_hash_store_any` has no arm for it
   (`undefined method '[]=' for Symbol` on the generic branch). It passes only
   with a hand-written `.as(Hash(SpValue, SpValue))`. This is the
   emitted-union-member gap (BLOCKERS, iteration 670).
2. `listed`'s `r = block[:list].clone; r << "s"` needs the ARRAY element widen
   through a hash-literal element (`{list: [1, 2]}` -> `Array(SpValue)`), and the
   boxed array's `p` rendering then fails in Crystal's `Array#inspect` macro.

So program 1 stays a BUILDFAIL at its next seam; the measured cap for this item
is 1 PASS.

## Conclusion

Land the KEY-side widening for the shape where the store receiver resolves to an
element of a hash parameter (an index read of the parameter, or a local written
once from that element through `.dup`/`.clone`/`fetch`), and the caller passes a
hash literal there whose KEY family disagrees with the stored key's family: mark
that nested literal with `cr_mark_hash_box`, the existing boxed carrier. Do not
touch the value side.
