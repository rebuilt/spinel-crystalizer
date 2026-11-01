# Ruby's underscore-tolerant `String#to_i` on a boxed value

Date: 2026-11-01 (iteration 443).

## Question

`test/boxed_string_to_i_cruby.rb` is a baselined DIFF (fixable, family
`string-parse`):

```ruby
ys = ["1_000", 2]
p ys[0].to_i          # 1000  (got 1)
zs = [" -12_3x", 3]
p zs[0].to_i          # -123 (got -12)
ws = ["abc", 4]
p ws[0].to_i          # 0
vs = ["7__8", 5]
p vs[0].to_i          # 7
```

Ruby's `String#to_i` reads a single `_` BETWEEN digits and stops at any other
underscore. The receivers are boxed array elements, so the emitter answers
through `sp_to_i_any`.

## Measurement 1: the typed path already agrees

```sh
$ cat q.rb
s = "1_000"
p s.to_i
p "1_000".to_i
p " -12_3x".to_i
ys = ["1_000", 2]
p ys[0].to_i
```

Emission: `sp_to_i_arg(s, 10_i64)` for the typed receivers and
`sp_to_i_any(ys[0_i64])` for the boxed one. Built and run:

```
1000      <- sp_to_i_arg (sp_int_scan, Ruby-faithful)
1000
-123
1         <- sp_to_i_any (Crystal's to_i64)
```

So the Ruby rule already lives in `sp_int_scan` (its underscore arm requires
`prev_digit` and a following digit under the base); only the boxed helper used
Crystal's `String#to_i64`.

## Implementation

`sp_to_i_any(x : String)`/`(x : SpStr)` now call
`sp_int_scan(x, 10_i64, false, "Integer")` -- the same non-strict scan the typed
`to_i` arm uses, so both spellings share one rule. `sp_int_scan` (with
`sp_conv_base`, `TypeError`, `RangeError`) was gated on the typed conversion
flags only, so that block now also tags on `uses_to_i_any`.

Known and unchanged limitation (recorded by the test itself): past the Int64
word both paths raise `RangeError`, where CRuby answers a Bignum.

## Result

Manifest delta is 9 programs (every program that emits `sp_to_i_any` now also
carries `sp_int_scan`). A targeted run of all nine:

```
gains:       test_boxed_string_to_i_cruby  DIFF->PASS   (the target)
             test_block_next_value_join    BUILDFAIL->PASS  (iteration 436's gain, still un-adopted)
regressions: none
other moves: none        (test_float_round_nonliteral, test_format_arg_rooting,
                          test_poly_dispatch_type_receiver_classes and
                          test_poly_to_i_base keep PASS; three keep BUILDFAIL)
```

The target is byte-identical to CRuby on all four lines. Gate green (inventory
105/105 -- the row stays until the next full run adopts the transition --
ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,388**, DIFF **102** (11 fixable), BUILDFAIL 320,
REFUSED 7,347. Next item: the other fixable DIFF rows and the remaining concat
element-type programs.
