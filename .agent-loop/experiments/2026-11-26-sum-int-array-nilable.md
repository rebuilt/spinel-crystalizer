# n126 — `sum` over an Integer Array takes Ruby's accumulator, not Crystal's Union refusal

Date: 2026-11-26 (iteration 100)
Item: M3 frontier — a live BUILDFAIL singleton, a SPELLING gap.

## The live row (re-screened at HEAD `97ff21f22`)

```
test/map_bang_nil_elem.rb  (13 lines)
  Error: `Enumerable#sum` and `#product` do not support Union types. Instead,
  use `Enumerable#sum(initial)` ... with an initial value of the intended type
```

`a = [1, 2]; a[3] = 5` is the nil-extension gap store, so the emitted literal is
`Array(Int64 | Nil)`; the last line is
`p b.map! { |v| v.nil? ? -1 : v }.sum` and the emitted `.sum()` on
`Array(Int64 | Nil)` is refused by Crystal's own stdlib.

## What CRuby answers (probed, /tmp/sumx/nil.rb)

```
[nil].sum          -> TypeError: nil can't be coerced into Integer
["a"].sum          -> TypeError: String can't be coerced into Integer
[1, nil].sum(2.0)  -> TypeError: nil can't be coerced into Float
[nil, 1.5].sum     -> TypeError: nil can't be coerced into Integer   (the seed is still the Integer 0)
[1.5, 2.5].sum     -> 4.0        [].sum -> 0
```

So the accumulator is Ruby's own: the Integer seed, and a nil element is the
*accumulator's* coercion failure — a TypeError naming the accumulator's class,
not a `NoMethodError` on nil.

## Discriminating experiments

1. `.sum()` → `.sum(0_i64)` on `Array(Int64 | Nil)`: **still a build error**
   (`Int64#+(other)` has no `Int64 | Nil` overload), so the seed alone is not
   the fix — the nil has to be guarded where Crystal can see the guard's type.
   `/tmp/sumx/p.cr`, error text `expected argument #1 to 'Int64#+`…`.
2. The BLOCK form folds `reduce(initial) { |memo, e| memo + (yield e) }`, so the
   guard goes in the block: `(a).sum(0_i64) { |e| e || sp_sum_nil_coerce }`
   types the fold at `Int64` for a plain `Array(Int64)` AND for
   `Array(Int64?)` — one spelling for both, no nil-proof needed at the call.
3. `test/map_bang_nil_elem` is ONE seam: hand-patching only the `.sum` site
   leaves every other line already correct (its `.expected` is CRuby's, verified
   against live ruby before this change).

## The change

`src/codegen_crystal.c`, in the `sum` arms, immediately after the
`TY_FLOAT_ARRAY` compensated-fold arm (phase 579) and before the `Hash#sum` arm:

    /* Ruby's `sum` over an Integer Array folds onto the Integer 0 seed, so a nil
       element is the ACCUMULATOR's coercion failure — TypeError "nil can't be
       coerced into Integer" — while Crystal's `Enumerable#sum` refuses a Union
       element type outright, and `.sum(0)` alone still fails because
       `Int64#+` has no `Int64 | Nil` overload. Crystal's BLOCK form folds
       `memo + (yield e)`, so the guard goes in the block: it answers the
       element, and nil raises Ruby's error. The same spelling serves a plain
       `Array(Int64)` (the `||` arm is dead there), so no proof that the array
       holds nil is needed at the call. A Float Array stays with the compensated
       helper above (CRuby's Float sum is Kahan; Crystal's block fold is not),
       and a user class's own `sum` keeps its method. */
    if (recv >= 0 && block < 0 && argc == 0 && sp_streq(name, "sum") &&
        srt == TY_INT_ARRAY && !cr_user_method_ok(g, name, srt, 0)) {
      g->uses_sum_nil = 1;
      buf_puts(b, "(");
      cr_emit_recv(g, recv, b);
      buf_puts(b, ").sum(0_i64) { |__sn| __sn || sp_sum_nil_raise }");
      return 1;
    }

plus the gated helper in the prelude (`uses_sum_nil`):

    private def sp_sum_nil_raise : NoReturn
      raise TypeError.new("nil can't be coerced into Integer")
    end

## Deliberately NOT in this rung (recorded)

* The FLOAT arm: a nilable Float array still hits `sp_sum_f`'s `Array(Float64)`
  and stays a BUILDFAIL. Ruby's message there depends on whether the seed has
  already been coerced (`[nil, 1.5]` says Integer, `[1.5, nil]` says Float), and
  CRuby's blockless Float `sum` is the compensated fold — routing it through the
  block form would give the naive answer, which is phase 579's whole reason to
  exist. The right spelling is a nilable Float arm inside `sp_sum_f`.
* `sum` with a seed (`sum(2)`) keeps today's path: Crystal's refusal of a Union
  type is a build error for the nilable shape and none of the corpus reaches it.
* `sum` over a `String`/other element keeps Crystal's error (Ruby's is
  "String can't be coerced into Integer"), and the boxed/poly receivers are
  taken by the earlier `sp_sum_block_seed` / `sp_sum_any` arms.

## Landed (with one correction to the sketch above)

The helper also emits `class TypeError < Exception`/`end` before the def: Crystal
has no `TypeError`, so every rung that raises Ruby's class declares it beside the
raise (`grep -n 'class TypeError < Exception' src/codegen_crystal.c` shows the
same shape in ~20 other gated blocks). A repeated declaration reopens the class,
so a program that also needs it from another rung is unaffected.

Measured: the emission manifest changes for exactly 30 programs (all hash
changes, no program added or removed), all 30 re-run through the corpus harness:
29 PASS and 1 BUILDFAIL, and the only status move is `test_map_bang_nil_elem`
BUILDFAIL -> PASS. (`test_array_concat_boxed_into_nilable_number` is a baseline
BUILDFAIL on an unrelated `[]=` key kind and stays one.) No baselined PASS moved,
no new DIFF.
