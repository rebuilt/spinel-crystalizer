# 2026-11-25 — `<=>` with a MAYBE-NIL READER operand, and the step nil-limit seam (iteration 78, phase n107)

Item A of `## NEXT` is the two programs phase n106 left in the union-compare
cluster. Both fail with `expected argument #1 to 'Int64#>' to be Int64 or Number,
not (Int64 | Nil)` inside Crystal's `number.cr:233` (`Number#<=>`'s
`self > other`), but the `--error-trace` chains say two different things, and only
one of them is a `<=>`.

## Probe 1 — `test_multi_assign_ivar_type`: the chain names a USER spaceship

```sh
bin/spinel --target crystal test/multi_assign_ivar_type.rb -S > a.cr
crystal build --error-trace -o a.bin a.cr
```

```
a.cr:1903:15  instantiating 'V#<(V)'
              instantiating 'V#<=>(V)'
a.cr:1873:23  instantiating 'Int64#<=>((Int64 | Nil))'
number.cr:233 expected argument #1 to 'Int64#>' to be Int64 or Number, not (Int64 | Nil)
```

The emitted class is

```crystal
class V
  @maj : Int64?
  @min : Int64?
  include Comparable(V)
  def <=>(other : V)
    cmp = @maj.not_nil! <=> other.maj()      # <- a.cr:1873
    ...
  def maj
    @maj                                    # answers Int64?
```

So the RECEIVER side is already nil-handled (`@maj.not_nil!`, the guarded-read
rung), and the failing side is the ARGUMENT: `other.maj()` is a zero-argument user
READER whose ivar is nilable, so Crystal types the call `Int64 | Nil` and
`Int64#<=>` cannot take it. Ruby answers `-1`/`1` here (both ivars are real
Integers) and answers NIL whenever either side is nil — `<=>` never raises.

The emitter's nil-safe `<=>` arm (`src/codegen_crystal.c` :23901) already routes a
nil/poly operand through the gated `sp_cmp_nil_any` (iteration 496: 0 for two
nils, nil when either is nil, else `sp_cmp_any` or nil where that raises), and its
gate is:

```c
comp_ntype(recv) == TY_NIL || cr_is_poly(comp_ntype(recv)) ||
comp_ntype(argv[0]) == TY_NIL || cr_is_poly(comp_ntype(argv[0])) ||
cr_node_maybe_nil(g, recv) || cr_node_maybe_nil(g, argv[0])
```

`cr_node_maybe_nil` (:2401) sees only a literal `nil` and a local pinned
`nullable_int` — a maybe-nil user CALL is invisible to it. `cr_call_may_nil`
(:14293) is the predicate that already answers this question for a call (tail
answers nil / `ret_obj_may_nil` / a while-or-until tail), used by the argument and
receiver-read paths. **Hypothesis:** adding `cr_call_may_nil` to the `<=>` gate is
the whole rung.

A standalone hand-patch cannot settle it: the helper closure is
program-specific (`sp_cmp_any` calls the per-class `sp_cmp_user` overloads, which
this program does not otherwise emit), so the discriminating test is the real
emission with the gate change — cheaper than reconstructing the closure, and it
also exercises the `nil_ok = 1` the arm sets for both operands (which drops the
`.not_nil!` and hands `sp_cmp_nil_any` the real nil, exactly Ruby's operand).

## Probe 2 — `test_step_boxed_nil_limit_endless`: nil is a LIMIT, and it is endless

```
a.cr:1870:14  Error: expected argument #1 to 'Int64#>' to be Int64 or Number, not (Int64 | Nil)
```

```crystal
t = [nil, 9_i64][0_i64]
p((__sp_st0_a = 1_i64
__sp_st0_b = t
__sp_st0_a > __sp_st0_b ? __sp_st0_a.downto(__sp_st0_a + 1_i64) : __sp_st0_a.step(to: __sp_st0_b)).first(4_i64).to_a)
```

That `>` is the emitter's own emulation of Ruby's `begin > limit ⇒ descending
step`, and `t` is `Int64 | Nil`. CRuby (4.0.9) probed:

```
1.step(nil).first(4)      # => [1, 2, 3, 4]
1.step(nil, 2).first(4)   # => [1, 3, 5, 7]
1.step(by: 2, to: nil).first(4)   # => [1, 3, 5, 7]
5.step(nil).first(3)      # => [5, 6, 7]
```

A nil limit means ENDLESS and the direction stays ASCENDING. The compare fix is
therefore `limit.nil? ? recv.step : (recv > limit ? downto : step)`, which needs a
zero-argument endless `step` on the numeric arm (iteration 767's `SpStep0` covers
the union case).

But the same program's next line is

```crystal
p(sp_each_slice_enum((1_i64.step(to: t, by: 3_i64).to_a()), 2_i64).to_a.first(2_i64).to_a)
```

and `t` IS nil at run time: the `each_slice` arm materialises its receiver with
`.to_a`, which on an endless iterator never returns. Ruby answers
`[[1, 4, 7], [10, 13, 16]]` by pulling six values. So this program needs TWO
rungs — the nil-limit direction test and a non-eager path for a step whose limit
may be nil — and landing only the first turns a BUILDFAIL into a corpus TIMEOUT,
which is worse. The `p 1.step(t, 2).to_a` / `.sum` lines at the bottom (with
`u = [nil, 9][1]`, narrowed to `Int64` by the `.as(Int64)` cast) are safe; the
`.each_slice` line is not.

## Conclusion

Land the `<=>` operand rung only: extend the nil-safe `<=>` gate with
`cr_call_may_nil` so a maybe-nil user reader/answer counts as Ruby's nil operand,
which is one static predicate on a shape that cannot build today. Park the step
program with its two named seams (nil-limit = endless ascending; the `each_slice`
arm's eager `.to_a` over an endless iterator). The nil-limit compare alone is
corpus-harmful and must not land without the laziness fix.

## Landed (phase n107)

`cr_cmp_operand_nilable(g, node)` = `cr_recv_nilable_reader || cr_recv_nilable_getter
|| cr_call_may_nil` added to both operands of the nil-safe `<=>` gate. The plain
`cr_call_may_nil` alone did NOT fire for `other.maj()` (an attr reader whose ivar is
nilable is not a scope with a body in the sense that predicate asks), which is why
the predicate is the trio.

```sh
make -j"$(nproc)" bin/spinel
bin/spinel --target crystal test/multi_assign_ivar_type.rb -S > b.cr   # cmp = sp_cmp_nil_any(@maj, other.maj())
crystal build --release -o b.bin b.cr                                  # builds
./b.bin | diff -u - <(ruby test/multi_assign_ivar_type.rb)             # identical
bash scripts/crystal_emission_manifest.sh generate                     # 4 lines changed
```

Manifest delta exactly four programs — the target plus `test_array_op_to_ary_typed`,
`test_array_spaceship`, `test_issue_3319_comparable_mixed_sort` — and a four-program
corpus-harness run reports **4 PASS**: the new gain and the three baselined PASSes
held. 2,423 programs emitted, unchanged. Full gate green.
