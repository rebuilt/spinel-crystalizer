# Ruby's two-argument slice on a mutable String (iteration 741, 2026-11-05)

## Item

STATE frontier #1, the `handle_shape_r11` exposure:
`SpStr#[]` given 2 arguments (`sp_mut_slice`).

## Measurement

```ruby
s = +"abc"
s << "x" << ...
p s.size, s[0, 10]
```

emitted `s.[](0_i64, 10_i64)` against `SpStr#[]` (one argument only):
`wrong number of arguments for 'SpStr#[]' (given 2, expected 1)`. The
two-argument read is Ruby's `String#[start, len]`: a slice, or nil when the
start is outside `[-len, len]` or the length is negative. Crystal's SpStr has
only the single-index form, and the main call emitter reaches the generic
method spelling before the index path for this receiver.

## Change

A new arm next to the one-argument `sp_mut_index` arm emits
`sp_mut_slice(recv, i, n)` for a definite mutable String; the index-call helper
uses the same arm for a translated `slice(start, len)`. The helper is emitted
only behind `uses_mut_slice`:

```crystal
def sp_mut_slice(s : SpStr, i, n) : String?
  return nil if n < 0
  return nil if i > size || i < -size
  i += size if i < 0
  return "" if i == size
  s.to_s[i, n]?
end
```

(charcount indexing, as Ruby's String#[] and `String#[]?` agree there.)

## Result

Manifest delta exactly ONE program: `test_handle_shape_r11_poly_mutate_alloc_arg`
REFUSED→**PASS**, byte-identical to CRuby (`46`, `"abc2248810"`). No PASS
regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32 rows
with the stale `display` row, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD expected: **PASS 1,647 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED
7,219**.
