# A Struct constructor that omits members is refused by name (iteration 342)

## Finding

`Rec = Struct.new(:id, :name)` then `Rec.new` (no arguments): Ruby answers a Rec
whose members are nil, while the synthesized Crystal constructor is
`def initialize(@id : Int64, @name : String)` and Crystal rejects the call
("wrong number of arguments for 'Rec.new' (given 0, expected 2)").

Probed: declaring every member `T?` and defaulting the constructor arguments to
nil makes this program byte-identical to CRuby, but it changes the struct VALUE
MODEL for every struct program (member reads become nilable, so arithmetic on a
member would need the nil-use tally), so it is not a tail fix.

## Change

A call-site refusal: `Struct.new(...)`-class constructor with an argument count
different from the member count is named ("a Struct constructor that does not
pass every member (Ruby leaves the omitted ones nil; Crystal's synthesized
constructor requires them)").

## Result

Manifest delta is exactly one program: `test_struct_int_member_unboxed`
BUILDFAIL→**REFUSED**. BUILDFAIL 324→323, REFUSED 6,304→6,305, PASS/DIFF
unchanged. Expected at HEAD: **PASS 1,243**, DIFF 66, BUILDFAIL 323,
REFUSED 6,305.
