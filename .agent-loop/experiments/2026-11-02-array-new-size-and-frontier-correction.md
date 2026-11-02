# Frontier measured correctly; `Array.new(n)` fills nils (2 PASS)

Date: 2026-11-02 (iteration 481).

## Correction: the sole-obstacle numbers from iteration 480 were wrong

Iteration 480 folded the emitter's FIRST-obstacle summary line into a "sole
obstacle" count: it grepped `^spinel: ` only, so a program with forty reasons
counted as one. This iteration re-ran the whole refused set (7,345 programs)
with `SPINEL_CRYSTAL_WHYS=1` and aggregated BOTH prefixes (`spinel: ...` first
obstacle and every `spinel-crystal-why: ...` line), which is what
`scripts/crystal_obstacle_survey.sh` does. Corrected sole-obstacle histogram
(2,024 sole-obstacle programs):

```
 155  a side-effecting statement in a class/module body
 144  an instance variable with a poly/unknown type
  95  method '<<' is not available on this receiver (immutable String)
  77  a lambda/proc (`-> {}` / `lambda` / `proc`)
  70  pattern matching (`case ... in ...`)
  57  an integer that overflows 64 bits
  47  a keyword-argument hash in a positional position
  39  method 'method' is not in the Crystal subset
  38  method 'proc' is not in the Crystal subset
  32  keyword/rest parameters
  32  a yielding method in a program with a call on a poly (union) receiver
  30  method 'Rational' is not in the Crystal subset
  24  Hash.new(default) in value position
  23  method 'class' is not in the Crystal subset
  21  SplatNode
  21  a multi-assign with a non-local target
  21  a compiler-synthesized helper call (`__enum_each_with_index__0`)
  20  a `super` in a class whose superclass has no superclass
```

So iteration 480's "keyword/rest parameters: 540 of 551 sole-obstacle" and
"freeze/frozen?: 133 of 133" are corrected to 32 and (freeze bucket) far fewer
than 83; the arms measured there were still sound, but the frontier claim was
not. The `Set` bucket (92 first-obstacle programs) is a mirage: none of them is
close (17-24 reasons each, all from `packages/set/set.rb`: class-body statements
and poly dispatch), so a rename would buy nothing.

## `Array.new(n)` — the emitted program did not compile

`Array.new(n)` (one SIZE argument, no fill block) emitted a bare `Array.new(n)`.
Crystal cannot infer `Array(T)` from a size, so every such program was a
BUILDFAIL ("can't infer the type parameter T for the generic class Array(T)").
The naive fix (`Array(T).new(n)`) is wrong twice over: Ruby fills with NIL
(`Array.new(3) #=> [nil, nil, nil]`), and Crystal's one-argument
`Array(T).new(n)` is a CAPACITY hint that leaves the array empty (measured: size
0). The fill therefore goes through the existing Ruby-faithful constructor
helper — `sp_arr_new(n, SpValue.new(nil))` — which fills nils in the boxed
carrier and answers Ruby's `negative array size` text.

Manifest delta is exactly two programs, both gains:

```
test_array_new_bare_receiver   BUILDFAIL -> PASS   (iteration 480's exposure)
test_bundle_poly_b1            BUILDFAIL -> PASS
```

No other program's emission changed. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,420, DIFF 88 (2 fixable),
BUILDFAIL 314, REFUSED 7,335**.

Known residual recorded, not chased: `compact` on a boxed `Array(SpValue)` keeps
nil wrappers (`[nil, 1].compact` answers `[nil, 1]` where Ruby answers `[1]`).
That is pre-existing (an empty-literal boxed array diverges the same way) and is
the next boxed-array method seam, not a regression of this change.
