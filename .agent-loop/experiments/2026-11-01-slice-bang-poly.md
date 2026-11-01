# `slice!(start, len)` on a poly receiver

Date: 2026-11-01 (iteration 459). Frontier: the remaining blocker of
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` (iteration 458
fixed its `yield.prepend`; the next error was
`undefined method 'slice!' for SpStr`).

## Question

```ruby
def t_slice_bang_2 = yield.slice!(1, 2)
p t_slice_bang_2 { +"abc" }     # "bc"
p t_slice_bang_2 { [3, 1, 2] }  # [1, 2]
p t_slice_bang_2 { ["b", "a"] } # ["a"]
```

The receiver is a `yield` (a poly value) and SpStr has no `slice!` at all. The
existing `slice!` arm claims only ARRAY receivers (`sp_slice_bang2` for
`(start, len)`, `sp_slice_bang_r` for a Range), so this call fell through to the
raw Crystal call.

## Measurement: Ruby's rule, then Crystal's primitives

Ruby, for both String and Array (probed on 10 start/length pairs):

```
st = start < 0 ? len + start : start
nil when st < 0 || st > len || length < 0     (and nothing is mutated)
otherwise the run from st is clamped to the end,
st == len answers "" / []                      (in range, not nil)
```

Crystal's `[st, cnt]?` matches that exactly (`"abc"[3,1]?` is `""`,
`"abc"[4,1]?` is nil, `"abc"[0,10]?` is the whole string; the Array forms
likewise), so the helper only has to compute the clamped `cnt` and then mutate.

## Implementation

A gated `sp_slice_bang_any` (`uses_slice_bang_poly`), emitted only when used:

```crystal
def sp_slice_bang_any(x : SpStr, i : Int, n : Int) : String?
  ... x.replace(str[0, st] + (str[(st + cnt)..]? || "")); removed
def sp_slice_bang_any(x : Array(T), i : Int, n : Int) : Array(T)? forall T
  ... cnt.times { x.delete_at(st) }; removed
def sp_slice_bang_any(x, i : Int, n : Int)   # NoMethodError, Ruby's text
```

(`x : Array(T) : Array(T)? forall T` is required: a bare `Array?` return type is
rejected by Crystal.)

The emitter routes a two-argument `slice!` on a POLY/UNKNOWN receiver through
it, reading the operands nil-tolerantly.

## Result

Manifest delta is exactly 1 program. The targeted run gives
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` BUILDFAIL→**PASS**,
byte-identical to CRuby on all 17 lines (the `*`, `+@`, zero-argument `prepend`
and `slice!(1, 2)` site kinds together). No PASS regression, no new DIFF. Gate
green (inventory unchanged -- the row stays until the next full run -- ledger
agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,398**, DIFF 93 (3 fixable), BUILDFAIL **319**,
REFUSED 7,347.
