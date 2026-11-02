# Setter assignments answer their argument (1 REFUSED→PASS)

Date: 2026-11-02 (iteration 486). Item from STATE: the attribute-read seam
(`test/attr_assign_value_interp_order`) and constructor arguments that are
already-tracked locals.

## The program

```ruby
class K
  attr_accessor :a
  def initialize = (@a = +"x")
end
o = K.new
s = +"s"
r = "#{(o.a = s) << "1"}#{o.a = s}"
p [o.a, s, r]
```

The emitter already answers a setter assignment with its RHS (the write's own
return value is discarded, as in Ruby), so `(o.a = s)` evaluates to `s`. What it
did not know is that the RESULT is a mutable String: the tracking predicates
(`cr_value_is_spstr`) looked only at literals, locals in `spstr_locals`, `+@`,
`String.new`, chained shovels, struct-member reads and callee returns — not at a
setter call. So the `<<` on the assignment's value kept the
`String is immutable` refusal.

## Fix

`cr_value_is_spstr` now answers for a CallNode whose name is a setter (`…=`, not
a comparison operator) with exactly one argument: the value is that argument, so
its mutable handle is kept. The two-argument `[]=` form answers its VALUE
argument, which is also Ruby's rule.

## Measurement

Probe of the constructor-argument-as-local case (`s = String.new("x");
t = S.new(s); u = t.a; u << "!"`) already passes at HEAD — iteration 485's
call-site scan sees the argument expression and the local is tracked, so that
half of the item needed no change.

Manifest delta is exactly ONE program, the target:

```
test_attr_assign_value_interp_order   REFUSED -> PASS
```

No other program's emission changed, so no baselined PASS can move. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,430, DIFF 90 (2 fixable), BUILDFAIL 317, REFUSED 7,320**.
