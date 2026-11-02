# Frontier after the `String.new` rung (obstacle survey, iteration 476)

Date: 2026-11-01. No code change: this turn measured where the frontier moved
after iteration 474's rung and named the next sub-rungs precisely.

## The survey (current HEAD)

`scripts/crystal_obstacle_survey.sh` over 9,159 programs: 7,338 refused,
2,408 sole-obstacle. Largest `only` buckets:

```
  535  method 'X' is not in the Crystal subset
  173  the exception class 'X' has no Crystal equivalent
  158  a side-effecting statement in a class/module body
  144  an instance variable with a poly/unknown type
   95  method 'X' is not available on this receiver (immutable String, no <<)
   81  a lambda/proc
   70  pattern matching
   59  Crystal's Object has no such method
   57  an integer that overflows 64 bits
```

The String-mutator bucket fell **102 → 95** with iteration 474's rung, and the
refused total fell 7,345 → 7,338, which is the rung's measured effect on the
refusal frontier (its verdict effect is the 11 program gains already recorded).

## What the remaining 95 are (sampled, each measured)

Three singleton programs whose ONLY obstacle is the immutable-String `<<`:

- `test/array_concat_capture_identity.rb`: `$strings[0] << "!"` — the array
  holds `+"a"` (SpStr) but an ELEMENT READ is typed String, so the append is
  refused. Needs the element-read side of the SpStr tracking (the mutator
  dispatch exists; the read's `cr_read_may_spstr` does not answer for a
  container element of an `Array(SpStr)` global).
- `test/attr_assign_value_shared_string.rb`: `t = s.a` (a Struct member holding
  an SpStr) then `t << "!"` — the member's stored type is String, so the read is
  typed String. Needs per-member SpStr typing for Struct/Data slots.
- `test/attr_assign_value_interp_order.rb`: the same family (an attribute
  assignment value kept as a String while the slot is mutated through another
  name).

So the bucket's residue is three read-side representation seams (container
element, Struct member, attribute value), not one name rung — each small but
each needing its own tracking, and each must be measured for the
`unmutated-copy` divergence the programs' comments warn about.

## Conclusion

No source change, no PASS move; tree at HEAD and the gate green. Next items, in
measured order: (1) the element-read SpStr fact for a container element
(`cr_read_may_spstr` on an index read of a tracked `Array(SpStr)`), measured on
`test/array_concat_capture_identity`; (2) the class-body ordering rung (158,
needs analyzer order-awareness); (3) the class-value comparison and the
Hash-miss nil boundary. The driver's next full run must confirm iteration 474's
counts (1,416 / DIFF 89 / BUILDFAIL 314 / REFUSED 7,338) and re-baseline.
