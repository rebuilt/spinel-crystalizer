# 2026-11-13 — a Data member slot that a `new`/`with` site hands a shared String

Item from `STATE.md` `## NEXT` (iteration 5): the three `Data#with` programs
iteration 4 could not claim are all ONE rung — a member's slot type comes from
the constructor's argument values only.

## Hypotheses

H1. `test_data_with_shared_string_member` diverges only because a Data class is
excluded from the `S.new(...)`-site walk that decides the mutable-String member
slot (`cr_ivar_is_spstr`), so its `String` slot cannot hold the tracked `SpStr`
handle. Making the slot `String | SpStr` is enough for Ruby's answer (identity,
in-place mutation, `p`, `equal?`).

H2. `test_data_with_nil_member` needs the same family for nil: a `with(a: nil)`
site should mark the member nilable the way a `new` site does
(`cr_member_arg_may_nil`).

H3. `test_data_with_poly_member_coerce` refuses on the poly/unknown ivar
declaration itself (a parked representation item), not on `with`.

## Cheap discriminating programs

Baseline state (`bin/spinel --target crystal -S`, `SPINEL_CRYSTAL_WHYS=1`):

| program | verdict | first obstacle |
| --- | --- | --- |
| `test/data_with_nil_member.rb` | REFUSED | `with` refused (nil at a slot that cannot hold it); the WHYS names `to_h` because a refused call emits `nil` |
| `test/data_with_shared_string_member.rb` | emitted, BUILDFAIL | `expected argument 'data' to 'Section.new' to be String, not SpStr` |
| `test/data_with_poly_member_coerce.rb` | REFUSED | `an instance variable with a poly/unknown type` |

### H1 probe (hand-patched emitted `.cr`)

In `/tmp/.../exp/data`, the emitted `Section` body changed in exactly four
places — `@data : String | SpStr`, both `initialize` signatures, and the
`with(*, …, data : String | SpStr = @data)` default — nothing else:

```sh
crystal build -o s.bin data_with_shared_string_member.cr && ./s.bin > got.out
ruby test/data_with_shared_string_member.rb > ref.out; diff -u ref.out got.out
```

Result: **build clean, `diff` empty — byte-identical to CRuby 4.0.9**
(`"abc!"`, `"AB"`, `"abc!"`, `"def?"`, `true true true`, `"x"`, `"y"`).

Why it is exactly right: the analyzer types the member `TY_STRING`, but the
value sites hand it `buf`/`other`, both tracked mutable `SpStr` handles; the
`String | SpStr` spelling keeps the handle (`sp_ident` reads `same?` through the
Reference arm), `SpStr#inspect(io)` renders Ruby's string form for `p` and for
the synthesized `#<data Section …>` stringifier, and a value that really is a
plain String (`[65,66].pack("C*")`) stays a String.

### H2 probe (CRuby oracle)

```ruby
Row = Data.define(:a)
p Row.new(1).with(a: nil).to_h    # {:a=>nil}
p Row.new(1).with(a: "s")         # #<data Row a="s">
```

The nil arm alone is expressible, but the program's LAST line hands the same
member a String beside the `new` site's Integer: Ruby's member is an untyped
slot, Crystal's is not. The slot would need the UNION of every kind the sites
hand it (and Nil) — the boxed-container / emitted-union-member model, not the
slot-spelling rung. Nil widening alone moves this program REFUSED→BUILDFAIL, so
it is not a step forward and is not landed here.

### H3 probe

`M = Data.define(:entry, :xs)` with `xs: []` gives the member no element type,
so the declaration itself is refused. Unrelated to `with`; stays refused.

## Conclusion

Land H1 only: `cr_ivar_is_spstr`'s synthesized-constructor walk drops its
`is_data` exclusion, matches a member by KEYWORD as well as by position (a Data
is built by keyword as often as not), and additionally asks the class's own
`Data#with` sites, because Ruby's `with` stores the value it is given into the
new instance's member. H2's nil arm and H3 stay refused and are named in
`STATE.md` as the next items.

## What landed, measured

The first build of the new walk did **not** mark the member: `cr_value_is_spstr`
answers a local read from `spstr_locals`, which is filled in EMISSION order, and
a class body is emitted before the top-level `buf = +"abc"` that binds it. The
order-independent `cr_value_is_spstr_unordered` (the predicate
`cr_ivar_set_writes_spstr` already uses: follow the local to its single write)
is the right question here, and the emitted class then spells `@data :
String | SpStr`, both constructors and the `with` default — byte-identical to
CRuby through the corpus harness.

`scripts/crystal_emission_manifest.sh check` names a delta of exactly ONE
program (`test_data_with_shared_string_member`), so no other program's verdict
can move; a 6-program `data_with` subset run reports **4 PASS / 2 REFUSED**
(the target PASS, iteration 4's three `with` PASSes held, H2/H3 still refused),
0 regressions. Gate green: manifest regenerated with the one reviewed row,
inventory clean at 33 rows, ledger agree=115/refuse=17/diverge=2 (the two
standing NOTEs unchanged).

