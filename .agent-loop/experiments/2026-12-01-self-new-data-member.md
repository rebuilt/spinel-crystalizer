# 2026-12-01 — `self.new(<keywords>)` in a Data class method, and a nil-only Struct member

Item: `test/cls_fact_data_bare_new_members` (the n184 keyword-hash bucket's next
coherent member).

## What the target actually carries (two independent seams)

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/cls_fact_data_bare_new_members.rb -S
spinel-crystal-why: a keyword-argument hash in a positional position
spinel-crystal-why: an instance variable with a poly/unknown type: ...
[spinel-crystal] classes=4 methods=3 poly_sites=6 unsupported=2
spinel: test/cls_fact_data_bare_new_members.rb:10: a keyword-argument hash in a positional position (2 total outside the subset)
```

The handoff's 10-line reduction (`/tmp` probe) reproduced only the FIRST seam.
The target's mixed-literal `each` loops add a second, unrelated one, so the
reduction below had to keep `Pair`.

### Seam 1 — `self.new` is a SelfNode receiver

```ruby
# /tmp/exp/n186/b.rb
Size = Data.define(:w, :h)
Box = Data.define(:name, :size) do
  def self.explicit = self.new(name: "self", size: Size.new(w: 5, h: 6))
end
p Box.explicit.size.w
```
REFUSED at the keyword hash; the receiverless twin
(`def self.default = new(name: ..., size: ...)`) already emits.  The Data
keyword-constructor arm required `recv < 0` (`cr_own_data_class` proves only
that the enclosing scope is a cmethod of the Data class, which `self.new` also
satisfies).  Ruby's `self` in a class method IS the class, so the call is the
same constructor; the emission stays the BARE `new(...)` (inside the emitted
`def self.explicit()` a bare `new` resolves to the metaclass constructor).

### Seam 2 — a Struct member whose only value is `nil` is typed POLY

```
# /tmp/exp/n186/p1.rb
Size = Data.define(:w, :h)
Pair = Struct.new(:left, :right) do
  def self.build = new(Size.new(w: 7, h: 8), nil)
end
[Pair.build.left].each { |o| p o.w }
```
REFUSED with `DBG ivar Pair @right ty=50 safe=0` (TyKind 50 = TY_POLY,
`cr_ivar_reads_safe` = 0).  The ivar declaration branch is:

```
else if (CR_POLY_IVARS && cr_is_poly(ci->ivar_types[i]) &&
         cr_ivar_reads_safe(g, ci, ci->ivars[i]))   -> "SpValue"
else                                               -> refuse
```

`cr_ivar_reads_safe` is PROGRAM-WIDE: it refuses when ANY poly local read is
the receiver of a call the emitter knows concretely (`o.w` here, `w` being
Size's generated member reader), even though `@right` has no reads at all.  The
read path (`cr_node_is_spvalue`, the ivar-read unbox at src/codegen_crystal.c
~21792) and the write path do not consult it — only the DECLARATION does — so a
Struct/Data member is internally consistent when declared `SpValue`.

Probed (after loosening for `ci->is_struct` only):

| probe | build | run vs CRuby |
|---|---|---|
| p1 (`[Pair.build.left].each { |o| p o.w }`) | ok | identical (`7`) |
| g (`[Other.new(w: 3), Pair.build.left].each { ... }`) | ok | identical (`3`,`7`) |
| h (`[Size.new(...), Pair.build.left].each { ... }`) | ok | identical (`1`,`7`) |
| q2 (`s.b = "x"` / `S.new(2, 5)` on a nil-only member) | ok | identical (`"x"`,`5`) |

The generated ctor for a poly member is already
`def initialize(@left : Size, right); @right = sp_box(right); end` — an untyped
parameter that boxes, so a call site passing a concrete value cannot break it.

## Change (measured, not designed)

1. `cr_own_data_class`'s arm accepts `NK_SelfNode` as the receiver
   (`(recv < 0 || nt_kind(g->nt, recv) == NK_SelfNode)`); emission unchanged.
2. The poly-ivar declaration branch treats a Struct/Data member like a safe
   one (`... || ci->is_struct`), with the reason in the comment.

## Manifest delta — exactly 7 programs, ALL `NEW-EMIT` (no CHANGED row)

```
test_const_path_struct_class_value
test_boxed_setter_scalar_kinds
test_boxed_hash_local_walk_params
test_cls_fact_data_bare_new_members
test_class_value_new_block_param_literal
test_poly_recv_bytes_boxed_local
test_struct_attr_accessor_dynamic_new
```

All seven were REFUSED at the adopted baseline.  A targeted run:

```
PASS        test_boxed_setter_scalar_kinds
PASS        test_cls_fact_data_bare_new_members
PASS        test_const_path_struct_class_value
PASS        test_poly_recv_bytes_boxed_local
BUILDFAIL   test_boxed_hash_local_walk_params
BUILDFAIL   test_class_value_new_block_param_literal
BUILDFAIL   test_struct_attr_accessor_dynamic_new
```

**+4 PASS, 0 regressions, 3 REFUSED→BUILDFAIL exposures**, each at its own
unrelated seam:
- `boxed_hash_local_walk_params`: `transform_keys` on a `(Hash(SpValue, SpValue) | SpValue)`.
- `class_value_new_block_param_literal`: `[]` on a `(Array(Int64) | Pair.class | ...)`.
- `struct_attr_accessor_dynamic_new`: `Tok.new` given 1, expected 2 (a Struct whose
  short ctor the site does not satisfy).

Hazard measured while sizing: `p1`/`g`/`h` show no IVAR refusal until the
`.left` read sits inside a block over a mixed literal — the same program without
the `each` (`i.rb`, `j.rb`, `d.rb`) emits today, which is why the handoff's
reduction looked single-seam.  The blast radius is the manifest, not the
reduction.
