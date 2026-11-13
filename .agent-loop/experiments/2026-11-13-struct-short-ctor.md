# A Struct constructor that omits members

Date: 2026-11-13 (iteration 29)

## Hypothesis

Ruby fills the members a `Struct` constructor omits with nil
(`Rec.new` on `Struct.new(:id, :name)` answers `#<struct Rec id=nil, name=nil>`,
`S.new(1)` leaves `y=nil`). The emitter refused that shape by name
(`cr_emit_special`'s `argc != nivars` arm). Making every member of such a class
nilable -- the fact iteration 28 already spells in four places
(`cr_member_arg_may_nil`) -- plus a `= nil` default per constructor parameter
should let the call through unchanged.

## Probe: Crystal accepts the spelling

```
def initialize(@id : Int64? = nil, @name : String? = nil)
```
`Rec.new`, `Rec.new(1, "alice")` and a later `empty.id = 7` all compile and
answer exactly CRuby's lines (verified byte-for-byte, including
`p empty` -> `#<struct Rec id=7, name="bob">`).

Crystal requires a default on every parameter AFTER the first defaulted one
(`def f(@a : Int64? = nil, @b : String)` is "parameter must have a default
value"), which is why the whole class must be nilable, not just the omitted
parameters.

## Measured: which classes may take the defaults

`cr_struct_short_ctor(g, ci)` decides per class from the `S.new(...)` sites:

* a site with FEWER plain positional arguments than the class has members
  (a zero-argument call has no `ArgumentsNode`, so `call_args` returns NULL --
  the first implementation `continue`d there and never saw `Rec.new`, the
  measurement that found it);
* no splat / keyword hash / block argument (a `keyword_init: true` class is the
  second shape and keeps its refusal);
* every member's READ can hold nil (`cr_member_reads_accept_nil`, the gate
  `cr_member_arg_may_nil` already applies: a print argument, a nil/equality test,
  a conditional predicate, a return -- not a receiver position);
* the chain declares no `initialize` of its own (its overload would make
  `new(...)` ambiguous);
* `nmembers == nivars` -- no EXTRA ivars. A Struct body's `attr_writer`, a
  method's own ivar, or one `instance_variable_set` creates is NOT a Ruby member
  (`P3.new(1).to_a` is `[1]`, not `[1, nil]`) while the emitted ctor takes every
  ivar, so that arity is not the member list.

`Data` is excluded: Ruby raises `ArgumentError: missing keyword: :b` for a short
Data list, so it keeps the refusal.

## Measured: 69 affected programs

`grep -l "Struct.new" test/*.rb` (451 files) emitted with
`SPINEL_CRYSTAL_WHYS=1`; 69 printed the refusal reason. The subset run

```
bash scripts/crystal_corpus.sh <the 69> /tmp/exp/struct-short/run2 8
```

reports **PASS 1 / REFUSED 68** -- `test_struct_int_member_unboxed`
REFUSED->PASS, zero other status changes, zero new DIFF. The manifest delta is
exactly that one program (`test/crystal_emission_manifest.txt`, 2,088 emitted).

Five of the 69 had the refusal as their SOLE named obstacle:
`test_struct_int_member_unboxed`, `test_poly_ivar_set_frozen`,
`test_defined_ivar_attr_writer`, `test_struct_kw`,
`test_struct_member_array_literal_element`.

## Measured: the wider variant (members-only constructor) -- REVERTED

Making the ctor take `nmembers` parameters (extra ivars keep their own nilable
declaration) and comparing the call arity against `nmembers` instead of `nivars`
moves two MORE programs out of REFUSED, but both land in DIFF, so it was
reverted:

* `test_poly_ivar_set_frozen` -- `undefined method 'instance_variable_set' for S`:
  the per-class `sp_ivar_get`/`sp_ivar_set` are deliberately not emitted for a
  Struct ("a Struct's members are NOT Ruby ivars", `cr_emit_class`), while the
  analyzer DID register the `@z` that `instance_variable_set` creates as an extra
  ivar. Ruby's answer for `instance_variable_get(:@z)` after the set is 1. The
  fix is the struct ivar surface restricted to `ivar_set_names` members, which
  belongs with the members-only ctor rung.
* `test_defined_ivar_attr_writer` -- a PRE-EXISTING hidden divergence, measured
  independently of this change: `defined?(@version)` answers
  "instance-variable" from the start (`p Parser.new.asked` is `nil` in CRuby,
  `"instance-variable"` in the emitted program) because the emitter answers
  statically. CRuby's `defined?(ivar)` is a RUNTIME check (an ivar is "defined"
  once the object stored one; `attr_writer` alone does not), so the model needs a
  per-ivar assigned bit -- a rung of its own. That program must stay REFUSED, not
  become a DIFF.

The rest of the 66 are multi-obstacle programs.

## Result

`cr_struct_short_ctor` gates three things: the `= nil` defaults in the
synthesized constructor (`cr_emit_class`), the nilable member slots (through the
third arm of `cr_member_arg_may_nil`), and the call-site lift (the refusal arm in
`cr_emit_special`). **1 REFUSED->PASS**, 0 regressions, 0 new DIFF.
