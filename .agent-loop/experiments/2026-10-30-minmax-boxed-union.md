# min/max over a boxed-union array (iteration 304) -- measured, not landed

## Finding

The splat rung (iteration 302) exposed `test_array_literal_minmax_splat`:
`[7, *[]].max` unifies the literal to `Array(Int64 | SpValue)` (an empty
literal is the boxed `Array(SpValue)`), and the array min/max arm routes to the
runtime's `sp_arr_max(a : Array(T))`, whose `a.max` cannot compare an
`Int64 | SpValue` element:

```
Error: expected argument #1 to 'Int64#>' to be Int64 or Number, not (Int64 | SpValue)
```

The natural fix is to compare through the existing `sp_cmp_any` (Ruby's `<=>`
with the ArgumentError for incomparable values), adding the SpValue unboxing the
comparator lacks:

```
def sp_cmp_any(x, y) : Int32
  x = x.raw if x.is_a?(SpValue)
  y = y.raw if y.is_a?(SpValue)
```

## Why it is not landed here

`sp_arr_max`/`sp_arr_min` live in the UNCONDITIONAL runtime block
(`crystal_runtime.h`, appended to every program), while `sp_cmp_any` is a
conditional helper (`uses_cmp_any`) in `codegen_crystal.c`. Making the min/max
helpers call the comparator therefore either (a) moves the comparator into the
runtime for every program, or (b) moves the min/max helpers into a conditional
block and teaches every caller to set both flags — in either case the emission
manifest changes for all 1,591 emitted programs, which cannot be subset-verified
in an iteration. The change also broke the build for a program that emits the
min/max helper but not the comparator (`undefined method 'sp_cmp_any'`), which
is the same finding from the other side.

## Result

Reverted; no source change. The tree stays at `ad446818f` and the counts at
**PASS 1,200**, DIFF 56, BUILDFAIL 333, REFUSED 6,348. The item needs the
conditional-helper refactor (min/max + comparator behind one flag) as its own
step.
