# The captured-block `super` wrapper (iteration 960)

## Hypothesis

Iteration 959 left one named refusal: `a bare `super` forwarding a captured
block to a yielding superclass method`. Crystal cannot resolve `super` at all
inside a method emitted `def m(a, &)` when the parent takes a block, but an
explicit `super(a) { |*__sp_super| yield(*__sp_super) }` forwards the captured
block. If that spelling is emitted for the shape, `test/super_into_returning_yield`
(the only corpus program whose sole obstacle is that refusal) should PASS.

## Why the enclosing method is marked yielding

`R#run` in the test writes no `yield` of its own: `def run(a); v = super; ...`.
The ANALYZER's super propagation (`analyze.c`, "A method whose `super` lands on
a yielding parent yields too") marks it `yields`, so the emitter spells
`def run(a : Int64, &)`. That is exactly the shape Crystal cannot resolve a bare
`super` in.

## Probe (`/tmp/exp/super-cap/probe.cr`)

```crystal
class P
  def run(a : Int64, &)
    return yield(a) if a > 0
    -1_i64
  end
  def each_v(xs : Array(Int32), &)
    xs.each { |x| return x if x > 2; yield x }
    :done
  end
end

class R < P
  def run(a : Int64, &)
    v = super(a) { |*__sp_super| yield(*__sp_super) }
    [v, a]
  end
  def each_v(xs : Array(Int32), &)
    r = super(xs) { |*__sp_super| yield(*__sp_super) }
    [r, xs]
  end
end

p R.new.run(5) { |x| x + 1 }
p R.new.run(-2) { |x| x }
p R.new.each_v([1, 2]) { |x| x }
```

Output: `[6, 5] / [-1, -2] / [:done, [1, 2]]` — the wrapper forwards one and two
yielded values, and a block whose value is the parent's `return` value too.

## Change

- `cr_super_fwd_ok` (new, beside `cr_def_shape`): the enclosing method's
  parameter list must be spellable as an explicit `super(a, b)` list — required
  and optional parameters with names, no rest / keyword / post / block
  parameter. Otherwise the old named refusal stays ("a bare `super` forwarding a
  captured block from a method with a rest/keyword/block parameter").
- `cr_super_ok`'s captured-block arm now returns **2** (accept, wrapper
  spelling) instead of refusing.
- `NK_ForwardingSuperNode`: `ok == 2` emits `super(<param names>) { |*__sp_super|
  yield(*__sp_super) }` through the new `cr_emit_super_fwd_args`; every other
  accepted shape keeps the verbatim `super` (and the literal block, if any).

## Measurement

- Emitted `test/super_into_returning_yield.rb`: `def run(a : Int64, &)` with
  `v = super(a) { |*__sp_super| yield(*__sp_super) }`; `crystal build` clean and
  the run is byte-identical to CRuby / `.expected`.
- Manifest delta: exactly one program (`test_super_into_returning_yield`, a
  line that changed from `-` to a hash).
- The 579 corpus programs whose source mentions `super` re-ran: one transition,
  REFUSED→PASS (the target); 0 PASS regressions, 0 new DIFF.

## The same shape through the program's Object method (a latent build error)

`cr_super_object_parent` accepted a bare, blockless `super` in a method that
captures its block when the program's Object method yields, and the emitter then
wrote a bare `super` inside `def twice(&)`. Probe:

```ruby
class Object
  def twice; yield 1; yield 2; end
end
class A
  def twice; v = super; [:a, v]; end
end
p A.new.twice { |x| x * 3 }
```

`crystal build` answers "'Object#twice' is expected to be invoked with a block,
but no block was given". So `cr_super_object_parent` now applies the same two
rules as the ancestor loop: a bare `super` from a capturing method returns 2
(the wrapper spelling, after `cr_super_fwd_ok`), and an explicit-argument
`super(x + 1)` keeps the existing "explicit arguments to a yielding superclass
method" refusal. With the wrapper the probe emits
`v = super() { |*__sp_super| yield(*__sp_super) }`, builds, and answers CRuby's
`[:a, 6]`. No corpus program emits this shape, so the manifest is unchanged by
this half.

## Residual (reached by no corpus program)

- `test_super_block_yields_on` and `test_super_into_yielding_parent` need block
  parameters / keyword+rest parameters in the forwarding method, so they keep
  the named refusal.
