# Boxed-element carrier, slice 2: the DISPATCHED-YIELD producer

Date: 2026-11-17 (driver iteration 19)

## Program

`test/dispatched_yield_element` (REFUSED at HEAD):

```ruby
class Base
  def bc = yield
  def go(s) = [bc { s }]
end
class Sub < Base
  def bc = yield
end
s = +"src"
a = Base.new.go(s)
a[0] << "!"
p a, s
```

CRuby prints `["src!"]` then `"src!"` — the array element IS `s`, the mutable
String, so the append is visible through both names.

Current refusal (HEAD):

    spinel-crystal-why: method '<<' is not available on this receiver
    (Crystal's String is immutable and has no <<; ...)
    ... test/dispatched_yield_element.rb:14

## Where the refusal stops

`cr_shovel_recv_boxed_elem` (the n5a gate) answers 0 for this shape for two
independent reasons, measured by emitting the program with the `<<` line deleted:

    a = Base.new().go(s)          # a : Array(String | SpStr)
    # in class Base:
    def go(s : String | SpStr)
      [(bc() do
      s
    end
    )]
    end

1. the local's single write is a CALL (`Base.new.go(s)`), not an ArrayNode, so
   the gate bails out before it ever looks at the elements;
2. the emitted element union is `String | SpStr` (the block answers the
   `String | SpStr` parameter), NOT `SpValue | SpStr`, so the existing
   `boxed` evidence does not apply. A new producer has to be *recognised* as a
   member of the union — the carrier helper itself already handles it.

## Cheapest discriminating program

Whether the shipped `sp_boxed_elem_shovel` generic accepts a
`String | SpStr` receiver and appends through the SpStr arm:

```crystal
def sp_shovel(v, x) : SpValue | SpStr
  if v.is_a?(SpValue) ... elsif v.is_a?(SpStr) then v << x else raise end
end
s = SpStr.new("src")
a = [s] of String | SpStr
sp_shovel(a[0], "!")
p a, s.s          # => [#<SpStr @s="src!">], "src!"
```

Compiles and answers CRuby's value: a generic helper over a union does NOT
need a second spelling (a union does not distribute over overloads, but one
generic with `is_a?` arms covers it). Also confirmed `SpStr#inspect(io)` is
`@io.to_s.inspect(io)`, so `p a` renders `["src!"]` as Ruby does — the only
reason the hand probe differed was a mini struct without `inspect`.

## Conclusion

Extend ONLY the gate (`cr_shovel_recv_boxed_elem`): resolve the literal through
a zero/blocks-free call to a user method whose whole body is one array literal,
and accept the shape when

- the `[]` read's index is a CONSTANT integer, and
- that element is a dispatched call whose callee's whole body is `yield` whose
  block answer is a value whose emitted type may be the handle
  (`cr_param_is_spstr` on a parameter read, or an SpStr value), and
- every element's analyzer kind is String-ish (TY_STRING/TY_STRBUF/TY_NIL).

The constant-index requirement keeps the n5a rule intact and refuses the case
where a plain String sits at the indexed element (the helper's plain-String arm
is this model's frozen String, not Ruby's mutable one).

Siblings measured the same turn: `test/route_dispatch_instance_exec` refuses at
`values[1] << "!"` where `values`'s literal mixes two `instance_exec` answers
(no single `yield` body — a different producer) and
`test/array_concat_capture_identity` refuses at `$strings[0] << "!"` on a GLOBAL
array slot. Neither is covered by this slice.
