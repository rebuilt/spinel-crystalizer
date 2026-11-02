# Struct members built from a mutable String (2 REFUSED→PASS)

Date: 2026-11-02 (iteration 485). Item from STATE: the Struct-member SpStr pair
(the concrete path into the immutable-String `<<` bucket), starting at
`test/attr_assign_value_shared_string`.

## The two seams

```ruby
S = Struct.new(:a, :b)
s = S.new(+"x", 1)
t = s.a
t << "!"
```

1. The synthesized member was declared `@a : String` (and the synthesized
   constructor `def initialize(@a : String, @b : Int64)`), while the call site
   passes `SpStr.wrap("x")` — measured build error: `expected argument #1 to
   'S.new' to be String, not SpStr`.
2. `t = s.a` was not recognized as a mutable String, so `t << "!"` kept the
   `String is immutable` refusal.

A Struct has no user-written `initialize`, so the emitter's ivar write-tracking
(`spstr_ivars`, keyed `c<cid>@<name>`) never records its members: the assign is
synthesized from the constructor call sites.

## Fix (emitter only)

`cr_ivar_is_spstr` now answers for a **Struct** member by reading the
constructor call sites: if any `S.new(...)` passes a known mutable String at the
member's position, the member is a mutable-String slot, so the existing
`String | SpStr` declaration path applies (the same union a user class's
`@a = +"x"` gets). The Struct's synthesized constructor spells the same union
(`@a : String | SpStr`), so `S.new(SpStr.wrap("x"))` type-checks and the handle
is not copied.

`cr_value_is_spstr` now answers for a **zero-argument Struct member read**
(`s.a`): the class is a `Struct`, the name is one of its members, and that member
is a mutable-String slot. A *program-defined* method of the same name on the
Struct (a non-synthesized scope with a real definition) shadows the reader and
keeps the old path, so a reopening that changes the answer is not mis-typed.

## Result

Manifest delta is exactly two programs, both gains, no other emission moved:

```
test_attr_assign_value_shared_string   REFUSED -> PASS
test_struct_member_block_param_store   REFUSED -> PASS
```

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD:
**PASS 1,429, DIFF 90 (2 fixable), BUILDFAIL 317, REFUSED 7,321**.

Next seams recorded: the same read-side fact is still missing for an ATTRIBUTE
read through a user class whose reader is synthesized differently
(`test/attr_assign_value_interp_order`), and for a member whose constructor
argument is an already-tracked local (the call-site scan only sees the argument
expression as written). `String#dup` still emits an immutable copy.
