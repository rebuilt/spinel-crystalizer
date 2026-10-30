# Union dispatch for a masgn target and the truthiness/return read (iteration 291)

## Hypothesis

`undefined method 'size' for Int64` on `return_in_begin_value_poly_method`
(`h, err = pair(x)` then `h.size`): the masgn targets are bound to a *union*
element type, but the union-local registration only recognized a mixed array
LITERAL, so `h.size` emitted `String?#size`. Two further bugs sat behind it:

- `sp_len_any`'s Int arm raises `NoMethodError`, but a program that emits the
  helper without any other NoMethodError user never got the
  `class NoMethodError < Exception` declaration — the helper did not compile
  (`undefined constant NoMethodError`). Any `size`/`length` on a union was
  therefore a build error.
- The masgn target's `.not_nil!` is skipped only when every read is nil-safe;
  a read consumed as an `if`/`while` predicate, an `&&`/`||` operand, or
  returned by `return` is nil-safe too (Ruby's nil is falsy, a returned nil is a
  value), but `cr_gap_read_ok` did not know those shapes. Prism wraps such a
  read in an `ArgumentsNode`, so the parent of the read is the ArgumentsNode and
  its grandparent is the if/return node.

## Change

1. The MultiWriteNode arm registers its targets as union locals when the RHS is
   a call typed TY_POLY_ARRAY (the same rule the mixed literal already had).
2. `cr_gap_read_ok` accepts a read whose parent is an if/unless/while/until
   predicate, an `&&`/`||` operand, a `return` value, or the `ArgumentsNode`
   wrapper of any of those.
3. `uses_len_any` now emits the NoMethodError declaration.

## Result

Measured over the 2 programs whose emission changed:

```
BUILDFAIL -> PASS  test_return_in_begin_value_poly_method
BUILDFAIL -> BUILDFAIL (unchanged)  test_issue_2924
```

No PASS lost; the ledger and the full gate are green. Expected at HEAD:
**PASS 1,169**, DIFF 56, BUILDFAIL 313, REFUSED 6,399.
