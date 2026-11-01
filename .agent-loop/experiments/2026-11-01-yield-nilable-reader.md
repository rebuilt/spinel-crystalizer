# 2026-11-01 — a yield of a nilable reader asserts at the yield (1 PASS)

## Item

`test_setter_value_temp_many_inlines`:

```ruby
class Box
  attr_reader :v
  def v=(x) = @v = x
end
class R
  def run(n)
    @b.v = n + 1   # ... through n + 8
    yield @b.v
  end
end
t += r.run(1) { |x| x * 2 }
```

`@v` is never assigned in an `initialize`, so the declaration is `Int64?` and
the generated reader answers `Int64?`; `yield @b.v` hands the block a nilable
value, so `x * 2` failed (`undefined method '*' for Nil`). Ruby would pass nil
only if the getter were read before any setter, and the block would then fail at
its own use.

## Change

The `yield` emitter asserts `.not_nil!` on an argument that is a nilable
reader, hand-written getter or ivar read. The analyzer typed the yielded value
by the ivar's inferred kind (the emitter's `T?` is a declaration-time
conservatism), so the assert keeps the block's parameter concrete — the same
contract the rest of the emitter trusts for operands and receivers.

## Result

Manifest delta is exactly 1 program: `test_setter_value_temp_many_inlines`
BUILDFAIL→**PASS**, byte-identical to CRuby on all twenty sums. No other
emission moved, so no baselined PASS could regress; no new DIFF. Agent gate
green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,371**, BUILDFAIL 334, REFUSED 7,347.
