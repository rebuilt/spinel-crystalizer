# 2026-10-28 — `Array#slice!` in place (+2 PASS)

## Shape

`slice!` was refused for every Array receiver ("Crystal's Array has no slice!;
it is not mutated in place"). Ruby removes the slice and answers it — nil when
the start is out of range or the length is negative — which Crystal can spell
with a helper pair:

```crystal
def sp_slice_bang2(a : Array(T), start, len) : Array(T)? forall T
  i = start.to_i64
  i += a.size if i < 0
  n = len.to_i64
  return nil if n < 0 || i < 0 || i > a.size
  m = a.size - i
  n = m if n > m
  r = Array(T).new(n)
  k = 0_i64
  while k < n
    r << a[i + k]
    k += 1
  end
  k = 0_i64
  while k < n
    a.delete_at(i)
    k += 1
  end
  r
end
```

plus `sp_slice_bang_r(a, range)` for the Range form (`begin`/`end`/exclusivity →
(start, len), then the same removal). Both are conditionally appended.

Three facts were learned by measurement:

1. a nilable `r.begin`/`r.end` does **not** narrow inside a ternaries' condition
   in Crystal (`r.begin.nil? ? 0 : r.begin.to_i64` is `undefined method 'to_i64'
   for Nil`); `r.begin.try(&.to_i64) || 0_i64` and a `te = r.end.try(…)` local
   are required;
2. `slice!` must be added to the nil_ok hand-off list in `cr_emit_expr` (only
   `[]`/`min`/`max`/`gets` were there), or `p a.slice!(9, 2)` is emitted with
   `.not_nil!` and raises instead of printing nil;
3. the `slice` name maps to the *index* read for String receivers (iteration 187)
   and `slice!` is a separate, mutating shape.

## Result

The 9 sole-obstacle `slice!` programs: **2 PASS / 7 REFUSED / 0 DIFF**
(`array_slice_bang_bounds`, `array_slice_bang_out_of_range`; the rest are String
`slice!` and poly-array forms, still refused). No baselined-PASS program calls
`.slice!`. Manifest diff: the 2 programs plus `string_slice_range` (re-run: still
PASS).

Expected adopted-relative counts: **PASS 1,039**, DIFF 71, BUILDFAIL 320,
REFUSED 6,515.
