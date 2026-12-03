# 2026-12-03 — a middle `.lazy` over a FINITE stored lazy chain (#3324 line 4)

## Hypothesis

`test/issue_3324_lazy_var_each_cons_relazy.rb` line 1 (the ENDLESS stored chain)
passes after n229. Line 4 is

```ruby
s2 = (2..30).lazy.select { |n| (2...n).none? { |d| n % d == 0 } }
p s2.each_cons(2).lazy.first(2)
```

`s2` is a FINITE lazy chain held in a local. Every read forces it, so the
emitter spells the local as the EAGER Array the stages built
(`cr_lazy_stored_ok`), while the analyzer types the local `Enumerator`. Two
gaps follow:

1. `s2.each_cons(2)` (blockless window) misses the materialized-window arm
   `cr_emit_poly_call` because the receiver's analyzer type is not an Array and
   it is not a blockless `each`-family CALL (`cr_recv_lazy_enum_value`), so the
   call is spelled as a plain Array/Iterator call with no window helper;
2. the middle `.lazy` cannot claim a kind: `cr_lazy_source(each_cons_call)` is
   0 (the call is neither a lazy-enumerable wrapper nor a Range/Array source),
   so the `.lazy` arm refuses with "method 'lazy' is not in the Crystal
   subset".

## Change measured

- new `cr_recv_lazy_stored_eager(g, recv, depth)`: a `LocalVariableReadNode`
  whose `lazy_alias_chain` names a chain whose bottom `lazy` has a NON-endless
  source (so the chain materializes eagerly). The depth argument bounds the
  mutual recursion a self-referential write could create;
- `cr_lazy_source` returns 1 for a blockless `each_cons`/`each_slice` whose
  receiver is such a local, so the middle `.lazy` claims kind 1 (its receiver,
  the window call, since the emission already builds the Array);
- the materialized-window arm accepts that local, keeps `nil_ok` (the local is
  never nil, and the nil assert named the wrong method), and appends `.to_a` so
  the helper always receives an Array (identity on an Array, materializing for a
  Range source and for the runtime `Enumerator`).

## Result

- `test/issue_3324_lazy_var_each_cons_relazy` REFUSED→**PASS**, byte-identical
  to CRuby (`[[2, 3], [3, 5]]` twice);
- the 65-program `.lazy` subset: 28 PASS (27 before), 37 REFUSED, 0 DIFF;
- `scripts/crystal_emission_manifest.sh check` named EXACTLY that one program
  as changed (2,728 → 2,729 emitted), so every other emitted program is
  byte-identical and no other status can move.

## Conclusion

The two pieces belong together: claiming the middle `.lazy` alone (the earlier
reverted attempt) emitted `sp_nil_recv(s2, "each_cons")` over the Array and
answered the Array's `first(2)` instead of the window's; with the window arm
recognising the stored-eager local the splice text is the eager window
Enumerator and `.first(n)` materializes it.

`first` on that helper reaches `sp_arr_head`, whose `responds_to?(:first)`
fallback answers the runtime `Enumerator#first(n)`, so no separate terminal arm
was needed.
