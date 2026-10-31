# A multi-argument `concat` must snapshot its arguments (iteration 335)

## Finding

Iteration 334's fold `(recv.concat(a0).concat(a1))` is exact only when no
argument aliases the receiver. Ruby evaluates EVERY argument before appending
any, so `a.concat(a, a)` on `[1, 2]` answers six elements; the fold appended the
grown receiver and answered eight. The driver's run `20261030-235837` caught it:
`test_concat_self_alias_snapshot` REFUSED→DIFF (the first divergence the concat
rung introduced).

## Fix

The multi-argument form now calls a CONDITIONAL helper (emitted only when used,
so no other program's prelude moves):

```crystal
def sp_concat_n(r, *args)
  d = args.map { |x| x.dup }
  d.each { |x| r.concat(x) }
  r
end
```

`dup` snapshots each argument before the first append; `r` is the receiver,
evaluated once. Probed byte-identical to CRuby on all seven shapes of the
program (int arrays, mixed arrays, arrays of strings, mutable strings, and the
mixed `x.concat(y, x, y)` case).

## Result

Manifest delta is 6 programs: `test_concat_self_alias_snapshot` DIFF→**PASS**;
`test_string_concat_chain_long` stays PASS; `test_safe_nav_push_nil_array`
unchanged BUILDFAIL; the three programs iteration 334 un-refused
(`test_concat_source_evaluated_once`, `test_poly_array_concat_unshift_rindex`,
`test_typed_array_concat_poly_arg`) stay BUILDFAIL on their next gap — an
element-type mismatch inside Crystal's `Array#concat` (`[2].concat([1, nil])`),
which is the nil-extension/typed-array family, not the multi-argument fold.

Expected at HEAD: **PASS 1,241**, DIFF 66, BUILDFAIL 327, REFUSED 6,303.
