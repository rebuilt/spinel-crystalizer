# A nil member argument to a `Data`/`Struct` constructor

Item: the iteration-27 handoff's rung, worth 2 measured PASSes
(`test/data_ctor_nil_member_call_arg`, `test/puts_shared_member_reader`).

## Hypothesis

Ruby's `Data`/`Struct` members hold whatever the constructor got, nil included
(`S.new(nil, 1)` → `#<struct S x=nil, y=1>`, `D.new(a: nil)` → `#<data D
a=nil>`), while the emitted class declares the member's CONCRETE type and the
synthesized constructor takes it, so the call site fails to build
(`expected argument 'a' to 'D.new' to be Int64, not (Int64 | Nil)`). If the
member slot and the ctor parameter are spelled `T?` for a member some
constructor site hands a maybe-nil value, both programs should answer CRuby.

## Probe (CRuby, oracle)

```
$ ruby -e 'D = Data.define(:a,:b); p D.new(a: nil, b: 1); S = Struct.new(:x,:y); p S.new(nil,1)'
#<data D a=nil, b=1>
#<struct S x=nil, y=1>
```

`D.new(1)` (a SHORT positional list) raises `ArgumentError: missing keyword:
:b`, and `S.new(1)` fills `y=nil` — the Struct short-arg shape is a separate
rung (the emitter already refuses it by name).

## Hand-patched emitted program (both targets)

`test/data_ctor_nil_member_call_arg`: `@a : Int64?` (decl + positional and
keyword ctor params), `with`'s `.not_nil!` dropped for that member,
`deconstruct_keys`'s value union `Int64?`, and the Struct `S`'s `@y : Int64?`
with `Enumerable(Int64 | Nil)` / `Enumerator(Tuple(Int64 | Nil, Int32))`:
byte-identical to CRuby.

`test/puts_shared_member_reader`: `Key`'s `@digest : String?` (decl + both ctors
+ `with` + `deconstruct_keys`): `abc\nabc\n\ndef\n|\n`, byte-identical.

So four spellings must agree per member: the declaration, the ctor parameter,
the Enumerable element union (Struct), and `deconstruct_keys`'s value union
(plus `with`'s not-nil assertion). Nothing else reads the member's type.

## Where the nil fact comes from

`ClassInfo.ivar_nullable_int` carries it for Integer/Float members only (an
analyzer fact for the C backend's nil arithmetic), so the emitter decides it
itself from the constructor call sites — the same place `cr_ivar_is_spstr`
already decides the mutable-String handle for a Struct. The argument may be nil
when it is a literal nil, a conditional with a nil branch, a local the emitter
pins nilable (or whose only write may be nil), a PARAMETER a call site hands a
maybe-nil value (`def t(v) = v` forwards it), or a user-method call whose body
tail may answer nil (`def r(x) = x.zero? ? nil : x`).

## Safety gate (measured trap)

Widening the slot can break a program that USES the member where nil does not
compile (`d.a.size`), which `cr_ivar_reads_accept_nil` already guards for
ivars. The member read is a plain Crystal call (no assert), so the same rule is
applied: a member read is accepted only as a print argument, a nil/equality
test, a conditional predicate, or a store into a slot that already holds nil.
A receiver read is NOT accepted (a missed gain, never a build error).

## Result

See the STATE entry; the implementation follows this design.
