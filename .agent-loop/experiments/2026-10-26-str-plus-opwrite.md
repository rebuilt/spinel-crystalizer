# 2026-10-26 — `out += v` with a union operand (String#+ cluster, seam 1)

- Date: 2026-10-26 (driver iteration 18 / loop 59)
- Item: the `String#+`-with-a-union cluster, cheapest seam first — the operator
  write. `test_issue_2875` is just:

  ```ruby
  table = [[1000, "M"], [4, "IV"], [1, "I"]]
  out = ""
  table.each { |num, sym| out += sym }
  p out
  ```

  The analyzer types `sym` as `Int64 | String` (the pair array's union), so the
  emitted `_cr_out += sym` is `String#+(Int64 | String)` — a Crystal compile
  error even though every element used is a String.

## Change

`NK_LocalVariableOperatorWriteNode` for `+=` on a `TY_STRING` local whose
operand is not statically a String (or SpStr) now emits:

```crystal
out = sp_str_plus(out, sym)
```

`sp_str_plus` concatenates a String and an SpStr and raises Ruby's `TypeError`
("no implicit conversion of nil/Integer/Float/Symbol/… into String") for every
other kind, which is what `String#+` does. A `class TypeError < Exception` is
emitted with it because Crystal has no such class. Both are appended only when
used (`g->uses_str_plus`).

The `+` call-site seam probed at iteration 17 is deliberately **not** landed
here: with it, `test_concat_print_poly_unbox` builds and then exposes the next
seam (a missing-key read on a poly-hash parameter raises KeyError where Ruby
answers nil), turning a BUILDFAIL into a new DIFF for no PASS. That seam needs
the nil-use scan to count a read in a nil-tested ternary branch as safe.

## Result

```
test_issue_2875  BUILDFAIL -> PASS
```

The emission manifest changed for exactly that one program (1,338 emitted /
6,601 refused unchanged), so no baselined PASS can move. The other four programs
of the cluster (`test_concat_print_poly_unbox`, `test_gc_grandparent_ivar_scan`,
`test_i1041`, `test_nullable_poly_hash_arg_unbox`) keep their BUILDFAIL status —
they hit the `+` call site, the nilable-returning-method type, or the poly-hash
missing-key read, not `+=`.

Expected corpus: **PASS 895, DIFF 72, BUILDFAIL 369, REFUSED 6,601**.
