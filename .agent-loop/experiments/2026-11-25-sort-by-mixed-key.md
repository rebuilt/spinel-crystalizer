# 2026-11-25 — `sort_by` with a MIXED array key: who calls `Number#<=>` (iteration 77, phase n106)

`## NEXT` Item A is the adopted run's largest BUILDFAIL cluster: four programs whose
first error is `expected argument #1 to 'Int64#>' to be Int64 or Number, not (Int64 |
String)` raised **inside Crystal's own `number.cr:233`** — `Number#<=>`'s
`self > other ? 1 : (self < other ? -1 : 0)`. The question the turn must answer is
WHO reaches that line, because that decides whether this is a call-site arm or the
comparator the emitter hands `sort_by`.

## Probe 1 — the error trace, re-emitted at HEAD

```sh
bin/spinel --target crystal test/issue_2876.rb -S > a.cr
crystal build --error-trace -o a.bin a.cr
```

```
a.cr:1868:24  instantiating 'Array(Tuple(String, Int64))#sort_by()'
array.cr:1740 instantiating 'Array(Tuple(String, Int64))#sort_by!()'
array.cr:1765 instantiating 'Array(Int64 | String)#<=>(Array(Int64 | String))'
array.cr:249  instantiating '(Int64 | String)#<=>((Int64 | String))'
number.cr:233 expected argument #1 to 'Int64#>' to be Int64 or Number, not (Int64 | String)
```

So it is NOT a source-level `<`: the emitter lowers `hash.sort_by { |k, v| key }` to
`(hash).to_a.sort_by { |k, v| key }` (the Hash pair passthrough, `src/codegen_crystal.c`
~:39511) and the program's KEY is a MIXED array literal — `[-n, w]` gives
`Array(Int64 | String)`. Crystal's `sort_by` compares those keys with `<=>`,
`Array#<=>` compares element-wise, and the element union `(Int64 | String)` resolves
to `Number#<=>`, which cannot take a String. Ruby compares dynamically and answers.

Re-reading the four programs splits the cluster in three seams, only the first of
which is this one:

| program | key / operand | seam |
| --- | --- | --- |
| `test_issue_2876` | `sort_by { \|w, n\| [-n, w] }` on a Hash | mixed key |
| `test_hash_sort_by_key_rooted` | `[-n, w]`, `[v.odd? ? 0 : 1, "#{k}"]` | mixed key |
| `test_multi_assign_ivar_type` | `@maj <=> other.maj` on poly ivars, `(Int64 \| Nil)` | poly `<=>` |
| `test_step_boxed_nil_limit_endless` | `__sp_st0_a > __sp_st0_b` in the step/downto arm | step iterator |

## Probe 2 — does the existing Ruby comparator answer this key?

`sp_sort_by_any` (iteration 699) already spells Ruby's stable Schwartzian and compares
keys with `sp_cmp_any`, whose Array arm is Ruby's `Array#<=>` (element-wise, `same?`
guard, length tiebreak). Two things had to be measured: that a **two-parameter block
binds to a `Tuple` element** through the generic helper, and that the answer matches.

```crystal
def sp_sort_by_any(a : Array(E), &block : E -> K) : Array(E) forall E, K
  a.map_with_index { |e, i| {block.call(e), i, e} }
   .sort { |x, y| r = sp_cmp_any(x[0], y[0]); r != 0 ? r : (x[1] <=> y[1]) }
   .map { |t| t[2] }
end
counts = {"the" => 3_i64, "dog" => 1_i64, "cat" => 3_i64}
p sp_sort_by_any(counts.to_a) { |w, n| [(-(n)), w] }.map { |t| [t[0], t[1]] }
```

CRuby answers `[["cat", 3], ["the", 3], ["dog", 1]]` (stable: `cat` before `the` on the
3 tie, input order); the build answers the same, so Crystal does expand the tuple into
the block's two parameters.

## Probe 3 — the target, hand-patched

`test/issue_2876.rb`'s emitted program, `ranked = (counts).to_a.sort_by do … end` →
`ranked = sp_sort_by_any((counts).to_a) do … end` plus the two helpers: builds, exits
0, stdout `the: 3` / `dog: 1` — **byte-identical to CRuby**.

## Conclusion

The rung is the KEY's type, not the call site: when the `sort_by` key is an array
literal whose elements do not all map to the same emitted type, the lowering must use
the Ruby comparator instead of Crystal's `<=>`. That is a per-block static test
(`cr_block_key_mixes_kinds`), so a uniform key (`sort_by { |k, v| v }`,
`"#{n}#{w}"`, `-v`, `k`) keeps its current emission — which is what bounds the
manifest delta to the programs that actually fail. `test_multi_assign_ivar_type` and
`test_step_boxed_nil_limit_endless` stay BUILDFAIL: their union reaches a poly `<=>`
and the step iterator's own compare, not the sort key.

Residual, recorded rather than fixed: for a truly INCOMPARABLE key pair `sp_cmp_any`
raises with the ELEMENTS' classes (`comparison of Int64 with String failed`) where
CRuby names the key arrays (`comparison of Array with Array failed`). No program in
the measured subset prints one; if one ever does it is an inventory row, not a silent
difference.
