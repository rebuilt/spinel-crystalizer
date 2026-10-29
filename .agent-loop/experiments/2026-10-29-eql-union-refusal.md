# `eql?` / `equal?` on a union receiver: a refusal, after the translation was measured

Date: 2026-10-29 (iteration 246)
Frontier item: the `undefined method 'eql?' for …` build-fail cluster (4
programs: two on `Int64 | Range`, two on `Array`), continuing the union-receiver
refusal family from iterations 241 and 244.

## Experiment 1 — the translation the helper supports

`sp_eql(a, b)` (iteration 184) is generic and dispatches at run time (numeric
class strictness, Range endpoints with `eql?` and exclusivity, else `==`), so it
can take a union. The `eql?` arm only claimed a CONCRETE receiver
(`srt != TY_POLY`), so a union went native and failed to build. Widening the arm
to `cr_value_emitted_union(g, recv)` makes `test_boxed_range_eq_float_range`
build and match CRuby on 15 of its 17 lines — then:

```ruby
p [r, f].uniq.size     # CRuby 2 (eql? + hash), emitted 1
p h[(1.0..10.0)]       # CRuby nil (eql? + hash key), emitted 1
```

i.e. a BUILDFAIL→DIFF conversion: the container model (`uniq`, Hash keys)
compares with Crystal's `==`, not Ruby's `eql?`+hash — the same conclusion
iteration 197 reached for the `eql?` rung. Reverted, not landed.

## Experiment 2 — the honest step

The same "strings-only / union" family now refuses `eql?`/`equal?` on a receiver
whose emitted value is a union (not a boxed SpValue, and not a user method). The
two `Int64 | Range` programs become REFUSED with a line-anchored reason; the two
`Array`-receiver programs do not move (their receiver is concrete, so a different
rung would be needed and its answer depends on the same container semantics).

## Result

Manifest delta is exactly two programs, both baselined BUILDFAIL:
`test_boxed_range_eq_float_range` and `test_boxed_range_eql` →
REFUSED. 0 PASS lost, no new DIFF.

Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 324, REFUSED 6,429.
