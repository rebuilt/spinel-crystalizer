# `String#insert` with a negative index

Date: 2026-11-01 (iteration 448). Frontier: the fixable DIFF row
`test_string_replace_prepend_insert_clear`.

## Question

The program ends with `s5 = +"abcd"; s5.insert(-2, "X"); p s5` and CRuby answers
`"abcXd"`. The emitted program printed six of the seven lines and died on the
last one:

```
Unhandled exception: Negative count: -2 (ArgumentError)
  from p.cr:481 in 'insert'
```

The emitted `SpStr#insert(i : Int, other)` is

```crystal
s = @io.to_s
@io.clear
@io << s[0, i] << other.to_s << s[i..]
```

so a negative index reaches Crystal's `String#[]` as a NEGATIVE COUNT.

## Measurement: Ruby's rule

```
["abcd", -1, "abcdX"]   ["abcd", -2, "abcXd"]   ["abcd", -5, "Xabcd"]
["abcd",  0, "Xabcd"]   ["abcd",  4, "abcdX"]
["abcd",  5, IndexError, "index 5 out of string"]
["abcd",  6, IndexError, "index 6 out of string"]
["ab",   -1, "abX"]     ["ab",    3, IndexError, "index 3 out of string"]
```

i.e. `pos = i < 0 ? len + i + 1 : i`, and `IndexError("index N out of string")`
when `pos < 0 || pos > len`. The same rule covers an index past the end, which
the current `s[i..]` would turn into nil.

`String#insert` also rejects a non-String argument in Ruby
(`TypeError: no implicit conversion of Integer into String`); the emitted
SpStr method does `other.to_s`. That is pre-existing and unchanged by this
rung (no corpus program inserts an Integer) -- it is noted, not fixed here.

## Implementation

- `cr_emit_call_special`'s mutable-String mutator block gains an `insert`
  arm (two arguments, no block) that emits `sp_mut_insert(recv, i, other)`.
- A gated runtime helper:

  ```crystal
  def sp_mut_insert(s : SpStr, i : Int, other) : SpStr
    n = s.size
    j = i < 0 ? n + i + 1 : i
    raise IndexError.new("index #{i} out of string") if j < 0 || j > n
    s.insert(j, other)
  end
  ```

  (`s.size` is Ruby's character count and `IndexError` is Crystal's own class,
  so no extra declaration is needed.)

The `SpStr#insert` body in the unconditional runtime is untouched, so programs
that never insert into a mutable String do not move.

## Result

Manifest delta is 4 programs. A targeted run of all four:

```
test_string_replace_prepend_insert_clear  DIFF     -> PASS   (the target)
test_string_index_assign_through_container PASS    -> PASS
test_yield_string_mutator_tail            PASS     -> PASS
test_string_boxed_local_iterator_element  BUILDFAIL -> BUILDFAIL
```

No PASS regression, no new DIFF. Gate green (inventory unchanged -- the row
stays until the next full run adopts the transition -- ledger agree=107
refuse=19 diverge=2).

Expected at HEAD: **PASS 1,391**, DIFF **99** (9 fixable), BUILDFAIL 320,
REFUSED 7,347. Next item: the remaining 9 fixable DIFF rows
(`test_route_bang_to_s_arg`, `test_optional_format_operand_hold`,
`test_string_case_map_default_i`, ...).
