# 2026-10-28 — `String#slice!` on a mutable buffer (+2 more PASS)

## Shape

`String#slice!` removes a part of the string **in place** and answers it (nil
when it does not apply). A plain literal is frozen in Ruby, so only a mutable
receiver (`+"x"`, `String.new`) can be sliced; the backend models those as
`SpStr`, which already has `to_s` and `replace(other)` — enough for a
copy-out/cut/rewrite helper family (conditionally appended):

```crystal
def sp_str_bang_cut(s : SpStr, i : Int64, n : Int64) : String?
  str = s.to_s
  return nil if n < 0 || i < 0 || i > str.size
  m = str.size - i
  n = m if n > m
  out = str[i, n]
  s.replace(str[0, i] + str[(i + n)..])
  out
end
```

with `sp_str_slice_bang_i` (one index), `_2` (start, len), `_s` (a substring, by
first occurrence) and `_r` (a Range, begin/end/exclusivity → (start, len)).

## Dispatching, and the two build errors that shaped it

The first version chose the helper by *node kind* and treated anything else as an
index. Two programs then failed to build and were converted to named refusals:

- `test_string_slice_bang_many_bindings` passes a Range held in a **variable**,
  so the node is a local read: the dispatch must test the *type*
  (`TY_RANGE`/`TY_FLOAT_RANGE`), not the node kind.
- `test_string_regexp_group_index` calls `slice!(/re/, n)` and
  `slice!(/re/)`: a Regexp argument has no `to_i64`, so a non-integer
  start/length pair and a Regexp-only call are refused by name.

## Result

The 9 sole-obstacle `slice!` programs: **4 PASS / 5 REFUSED / 0 DIFF**
(`array_slice_bang_bounds`, `array_slice_bang_out_of_range` from iteration 192
plus `issue_3084` and `string_slice_bang_value` now). No baselined-PASS program
calls `.slice!`; the manifest diff is the 2 newly passing programs.

Expected adopted-relative counts: **PASS 1,041**, DIFF 71, BUILDFAIL 320,
REFUSED 6,513.
