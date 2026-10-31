# A hand-written getter over a nilable ivar (iteration 324)

## Hypothesis

`test/implicit_reader_push_user_shift_def_getter.rb`:

```ruby
class Box
  def items = @items          # hand-written getter, no initialize
  def fill; @items = []; items << "a"; end
end
class Sub < Box
  def more; items << "b"; end
end
```

The class has no `initialize`, so the emitter declares `@items : Array(SpValue)?`
and synthesizes `initialize; @items = nil; end` (Ruby's ivar is nil before the
first write — honest). A direct `@items << x` already asserts `.not_nil!` (the
nilable-ivar rule), but a call THROUGH the getter does not: `items().<<(...)` on
`Array(SpValue) | Nil` does not build.

## Experiment 1 — the assert

`cr_recv_nilable_reader` already asserts `.not_nil!` for a generated
attr_reader whose ivar declaration is nilable. A hand-written getter whose whole
body is that one ivar read answers the same `T?`, so the same rule applies. The
lookup must walk the emitted parent chain (`Sub#more` calls the getter Box
defines), not just the enclosing class.

## Experiment 2 — the element spelling

With the assert in place the program still did not build: `items().not_nil!.<<("b")`
— the push through an inherited getter was not boxed, because the
empty-literal pin of `@items` (`Array(SpValue)`) was only reachable through
`cr_recv_pin_kind`'s attr_reader loop. A hand-written getter is the same shape
as a generated reader (`cr_single_ivar_body`), so the pin query now asks it too,
through the chain. One trap: the node's ivar name already carries the `@`
(`@items`), which is the key `cr_ivar_pin_kind_in` expects — prepending another
`@` silently misses.

## Result

Manifest delta is 3 programs: `test_implicit_reader_push_user_shift_def_getter`
BUILDFAIL→**PASS**, `test_safe_nav_void_method` BUILDFAIL→**PASS** (the same
nilable-getter assert on a safe-nav receiver), and
`test_anon_superclass_user_reflection_method` unchanged BUILDFAIL. No new DIFF,
no inventory change. Expected at HEAD: **PASS 1,225**, BUILDFAIL 343.
