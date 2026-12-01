# n161 — a nested array literal pushed a foreign element (`container_literal_through_sequence`)

## Hypothesis

`test/container_literal_through_sequence.rb` (the exposure n160 left) refuses
because the OUTER literal is not spelt as the boxed carrier (the widening scan
only follows the write value through single-statement parentheses) and because
the INNER array literals a push reaches (`x[0] << "q"`) are not widened at all.
Hypothesis: boxing BOTH levels, with the element store going through the already
existing `sp_shovel_boxed`, makes the program byte-identical to CRuby.

## Measurement

At the iteration-17 HEAD (`990283f90`), `bin/spinel --target crystal
test/container_literal_through_sequence.rb -S` emits (tail of the program):

```crystal
x = (lg(:lv)
[[1_i64], [2_i64]]
)
x[0_i64].<<("q")                       # Array(Int64)#<< String -> build error
x.tap { |__spz0| sp_store_any(__spz0, :sym);  }
SP_MAIN.sp_ti0 = sp_boxed_arr((lg(:iv)
[[3_i64], [4_i64]]
))
sp_shovel_boxed(SP_MAIN.sp_ti0.not_nil![1_i64], sp_box("r"))   # SpBox(Array(Int64)) -> runtime ArgumentError
SpGlob.gv = (lg(:gv)
[[5_i64], [6_i64]]
)                                      # Array(Array(Int64)) into Array(SpValue)? -> build error
CONST = (lg(:co)
[[7_i64], [8_i64]]
)
CONST[1_i64].<<("t")                   # build error
y = (lg(:one)
(lg(:two)
[[9_i64]]
)
)
y[0_i64].<<("u")                       # build error
```

`crystal build` stops at the first: `expected argument #1 to 'Array(Int64)#<<'
to be Int64, not String`.

A hand-patched `.cr` with (a) every base literal boxed and (b) every inner
element literal boxed:

```crystal
x = (lg(:lv)
([sp_box([sp_box(1_i64)] of SpValue), sp_box([sp_box(2_i64)] of SpValue)] of SpValue)
)
sp_shovel_boxed(x[0_i64], sp_box("q"))
...
SP_MAIN.sp_ti0 = sp_boxed_arr((lg(:iv)
([sp_box([sp_box(3_i64)] of SpValue), sp_box([sp_box(4_i64)] of SpValue)] of SpValue)
))
sp_shovel_boxed(SP_MAIN.sp_ti0.not_nil![1_i64], sp_box("r"))
...
SpGlob.gv = (lg(:gv)
([sp_box([sp_box(5_i64)] of SpValue), sp_box([sp_box(6_i64)] of SpValue)] of SpValue)
)
sp_shovel_boxed(SpGlob.gv.not_nil![0_i64], sp_box("s"))
...
CONST = (lg(:co)
([sp_box([sp_box(7_i64)] of SpValue), sp_box([sp_box(8_i64)] of SpValue)] of SpValue)
)
sp_shovel_boxed(CONST[1_i64], sp_box("t"))
...
y = (lg(:one)
(lg(:two)
([sp_box([sp_box(9_i64)] of SpValue)] of SpValue)
)
)
sp_shovel_boxed(y[0_i64], sp_box("u"))
```

builds and is **byte-identical** to CRuby 4.0.9 (`diff -u ref.out got.out` is
empty; six result lines plus the `$log` line).

Why `sp_shovel_boxed` then works: each inner element is `SpBox(Array(SpValue))`
(`sp_box(Array(SpValue))` takes the `forall T` Array overload), and the helper's
`when Array(SpValue)` arm appends into it; the previous spelling boxed a
concrete `Array(Int64)`, whose element type cannot take the String, so the
helper fell into `sp_scalar_send` and raised `ArgumentError` (measured on a
reduced program: `p3.rb` with `x = [[1],[2]]; x << :sym; x[0] << "q"` printed
`undefined method '<<' for SpBox`).

`cr_seq_value` ALREADY looks through a multi-statement `(a; b)` (it takes the
body's LAST statement through `cr_body_value`), so the "single-statement
parentheses" limit is not in that helper: it is in the CALLERS that test
`nt_kind(val) == NK_ArrayNode` on the raw write value (`cr_literal_store_widens`
in the local-write arm, `cr_const_push_widens`, `cr_const_init_value`).

## Conclusion

Three pieces:
1. a new pre-pass that marks the inner element literal and the base literal as
   boxed carriers (`arr_box_lits`) and pins the base as the poly carrier;
2. the local-write arm looks through the sequence before asking
   `cr_literal_store_widens` (that is what pins `x` when `x << :sym` widens it);
3. `cr_recv_pin_kind`'s CONSTANT branch answers the boxed carrier for an
   initializer literal that the scan marked.

Counts to be measured with the manifest delta (2,516 emitted at HEAD).
