# Iteration 369: `map!` with a foreign block answer widens the receiver (+1 PASS)

## Hypothesis

`a = [1, 2]; a.map! { |x| x.to_s }` replaces every element with a String, but
`Array(Int64)#map!` rejects the block's answer (`Array(Int64)#unsafe_put … not
String`). The pinned-carrier arm for `map!`/`collect!` already exists
(`sp_map_bang_boxed`, which boxes each answer), so only the DECLARATION scan was
missing — the same shape iteration 361 fixed for `push`/`[]=`.

## Experiments

1. Adding `map!`/`collect!` to `cr_literal_store_widens` (block tail kind
   differs from the literal's element kind) widens the literal, and the
   program then fails in `c.map! { |s| s.length }` on `s.size`: the block reads
   the WIDENED element (SpValue), so the block's own uses lose the type.
2. Hand-patching the emitted program with per-kind folds
   (`&block : String -> U`, `yield sp_unbox_s(a[i])`) makes the whole program
   byte-identical to CRuby, so the shape is one helper family, not a rung.
3. The analyzer's array type of the local is the POST-mutation one
   (`c` reads back as Int after `map!`), so the original element kind has to
   come from the literal: `cr_literal_local_elem` returns the homogeneous
   literal's element spelling. The map! arm picks `sp_map_bang_boxed_i/_s/_f`
   from it (Int64/String/Float64), falling back to the plain fold for any other
   element kind. Each typed fold is emitted only when used.

## Result

Manifest delta is two programs: `test_map_bang_widens_element_type`
BUILDFAIL→**PASS** (byte-identical to CRuby on all seven lines: String, Array,
Int, Bool and Float block answers, the narrow `e.map! { |x| x * 2 }` case, and
`f.join("-")` on the widened array) and `test_map_bang_empty_receiver`, which
stays PASS. No regressions, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A `map!`/`collect!` block answering a foreign kind widens a homogeneous array
literal and the fold unboxes the element the block reads. Expected at HEAD:
PASS 1,253, DIFF 66, BUILDFAIL 300, REFUSED 6,318.
