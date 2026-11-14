# The Struct ivar surface for an `instance_variable_set`-created ivar

Iteration 32 of the resumed loop. Item: `test/poly_ivar_set_frozen` (sized at
iteration 29, worth 1 PASS). Hypothesis: a Struct's Ruby-member surface must
count MEMBERS (`ClassInfo.nmembers`), not ivars, and the extra ivar is reachable
only through `instance_variable_get`/`set`.

## Measurement at HEAD (before the change)

```sh
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/poly_ivar_set_frozen.rb -S
# spinel: test/poly_ivar_set_frozen.rb:5: a Struct constructor that does not pass
# every member ... (1 total outside the subset)
```

`S = Struct.new(:a)` has `nivars = 2` (`@a`, `@z` from the
`instance_variable_set(:@z, 1)` in the `each` block) and `nmembers = 1`, so
`S.new(1)` tripped the ctor arity gate (`argc != nivars`), and
`cr_struct_short_ctor` refuses the extra-ivar shape (`nmembers != nivars`).

## Piece 1: member surfaces

The ctor arity gate (both the positional and the `keyword_init` arm) and every
member surface inside the struct block (`initialize`, `to_a`/`values`,
`deconstruct`, `dig`, `self.members`, `to_h`, `inspect`, `==`, `[]`/`[]=`) now
count `ci->nmembers` (the block binds `int nm = ci->nmembers`). `each`,
`each_with_index` and the `Enumerable(T)` union already did
(`cr_struct_elem_types`, `cr_struct_enum_member_conflict`).

A Struct ivar that is not a member is NOT assigned by the constructor, so its
declaration must be nilable — Crystal rejects
`@z : Int64` + `def initialize(@a : Int64)` with "this 'initialize' doesn't
explicitly initialize instance variable '@z' ... rendering it nilable" (probed).
`struct_extra` (`is_struct && !is_data && i >= nmembers`) adds the nil arm.

## Piece 2: the per-class `sp_ivar_get`/`sp_ivar_set` surface

Both helpers were gated `!ci->is_struct`; both now take
`cr_ivar_surface_ok(g, cl, i)`: a non-Struct class answers every declared ivar,
a Struct only its EXTRA ivars, and only the names the program spells in an
`instance_variable_set` (`ivar_set_names`). The free overloads
(`def sp_ivar_set(v : S, ...)`, `def sp_ivar_get(v : S, ...)`) are emitted for
such a Struct too, so a union receiver (`K | S | Int64`) dispatches per member
(Crystal expands a union argument over the overloads — probed) and the generic
arm still raises Ruby's NoMethodError for the Integer. Emission for a
non-Struct class is byte-identical (the helper accepts every ivar of a
non-Struct).

## Piece 3: the refusal that must survive

Lifting the ctor gate exposed a PRE-EXISTING divergence:
`test/defined_ivar_attr_writer` (a `Struct.new(:a)` reopened with
`attr_writer :extra`) turned REFUSED→DIFF because `defined?(@ivar)` is a
RUNTIME check in CRuby (an attr_writer alone leaves it nil until something
stores) while the emitter answers it statically from the program-wide write
scan. Measured diff: 12 of 18 lines differ (`Parser.new.asked` prints
`"instance-variable"` where CRuby prints nil, and a Struct member prints
`"instance-variable"` where CRuby prints nil). So `cr_struct_extra_ok` keeps
the named refusal for a Struct that carries an extra ivar no
`instance_variable_set` names — which is exactly the shape whose Ruby answer
depends on runtime assignment state.

## Result

```
PASS 79 / DIFF 1 / BUILDFAIL 10 / REFUSED 423  (513-program subset)
```

versus the run `20261113-134701` at the parent HEAD over the same 513 programs
(`grep -l 'Struct\.new\|instance_variable_set' test/*.rb`): the only status
changes are `test_poly_ivar_set_frozen` REFUSED→PASS (byte-identical to CRuby,
including the closed-stream FrozenError path) and `test_struct_keyword_init_inspect`
BUILDFAIL→PASS (iteration 31, landed after that run). `test_defined_ivar_attr_writer`
stays REFUSED. The manifest delta is exactly ONE row:
`test_poly_ivar_set_frozen`, `-` → a hash.
