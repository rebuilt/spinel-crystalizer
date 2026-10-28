# 2026-10-28 — the container-method cluster: one translation, two named refusals

## Item

Iteration 172's `equal?` rung converted 14 programs from REFUSED to BUILDFAIL and
named the cluster of container-method seams they hit. This iteration works the
whole 14-program list
(`awk '$1=="BUILDFAIL"{k=$2; sub(/^test_/,"",k); print "test/"k".rb"}'` over
`/tmp/exp/ident/run6/results.txt`), translating what the emitter can spell and
refusing by name what needs a representation change.

## Translated

1. **`Hash#update` with several hash arguments** (`test_hash_update_multi_arg`).
   The existing arm mapped `update` → `merge!` only for `argc == 1`; Ruby 3.x's
   `update(a, b)` folds several hashes in argument order, and since `merge!`
   answers self the chain is the same fold. Emitted as
   `h.merge!(a).merge!(b)`. **PASS** (was BUILDFAIL).
2. **`Array.new(array)`** is a shallow copy of that array
   (`Array.new(ints)`, `Array.new(["a","b"])`): Crystal's `Array.new` only takes
   a size and a bare `Array` has no element type to instantiate, so the copy is
   `array.dup` — same elements, new array, which is the identity Ruby gives it.
3. **`Array.new(n)` with only a size** is n nils; when the analyzer leaves the
   call with no concrete array kind the element type is spelled `Array(Nil)` so
   Crystal can instantiate it (`p(Array.new(2))`). A call the analyzer DID pin
   keeps the annotated form.

## Refused by name (REFUSED→ two conversions, no new DIFF)

4. **`Array#fill(value)` with a value of a different element kind**
   (`test_array_fill_string_alias`: `[1,2,3].fill(+"x")`). Ruby replaces every
   element, so the array becomes heterogeneous — a typed Crystal `Array(Int64)`
   cannot hold an `SpStr`. The analyzer reports the receiver as `poly_array` but
   the local is still emitted with its concrete element type, so the fill arm
   never fired and Crystal rejected it. Now refused at the call. This also
   converts `test_array_fill_widen` (BUILDFAIL at the baseline) to a refusal.
5. **`Array.new(arg)` whose argument kind is unknown** (`test_array_new_copy`'s
   `def f(v) = Array.new(v)` called with an Array and with an Integer): Ruby
   copies an Array and counts an Integer, and the two spellings differ, so a
   union needs a run-time dispatch the emitter does not have. Refused by name.

## Measured

The 14-program list through `scripts/crystal_corpus.sh 12`:

| verdict | before | after |
|---|---|---|
| PASS | 0 | **1** |
| REFUSED | 0 | **2** |
| BUILDFAIL | 14 | 11 |

The 11 remaining are the honest long tail, each with its own first error:
`Array(Int64)#<<` given an SpValue (needs element widening),
`equal?` on `Int64 | Random::PCG32` and on `SpStr` (needs the emitted-union
fact; a receiver-side SpStr guard was measured and rejected — it costs 2 PASS),
`combinations` on a union, blockless `map` (Ruby returns an Enumerator),
`RuntimeError#exception`, `read before assignment to local 'f'`,
`.size` on `Int64 | SpStr | String`, `File#sysread`, and `unshift` with a
converted element.

Manifest diff: 7 programs named — `test_hash_update_multi_arg` (REFUSED→hash),
`test_array_new_copy` and `test_array_fill_string_alias` and
`test_array_fill_widen` (hash→refused), and 3 BUILDFAIL programs whose emitted
text changed through the `update`/`Array.new` arms
(`test_bundle_poly_b1`, `test_merge_poly_hash_through_param`,
`test_rindex_regexp_polypoly_merge`). **No baselined-PASS program mentions
`.fill(`, `.update(` or `Array.new(`**, so no PASS can regress from these arms
(verified by grep over the baseline keys).

Expected adopted-relative counts: **PASS 1006**, DIFF 71, BUILDFAIL 320,
REFUSED 6,535 (1005 + 1; the two refusals move out of BUILDFAIL 321).
