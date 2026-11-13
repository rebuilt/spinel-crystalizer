# A `keyword_init: true` Struct constructor

Date: 2026-11-13 (iteration 30)

## Hypothesis

A `keyword_init: true` Struct takes its members BY KEYWORD: Ruby rejects a
positional list and fills every keyword the site omits with nil. The emitter
only knew the positional constructor (iteration 29's all-members form), so
`Session.new(pid: 1, name: "t", status: "s")` stopped on the named refusal
"a Struct constructor that does not pass every member" -- the argument list is
ONE `KeywordHashNode` against three members. The analyzer already records the
fact (`ClassInfo.kw_init`: `1` for true, `-1` for an explicit false, `0` for
unspecified) and the call side already emits a literal symbol-keyed keyword hash
as Crystal keywords (the Data arm), so the owed piece is the class side.

## Probe: CRuby's two classes reject each other's spelling

```
S = Struct.new(:a, :b, keyword_init: true)
S.new(a: 1, b: 2)   # => #<struct S a=1, b=2>
S.new(a: 1)         # => #<struct S a=1, b=nil>   (no required keyword)
S.new               # => #<struct S a=nil, b=nil>
S.new(1, 2)         # => ArgumentError: wrong number of arguments (given 2, expected 0)
S.new(a: 1, z: 9)   # => ArgumentError: unknown keywords: z
J = Struct.new(:a, :b)
J.new(a: 1)         # => #<struct J a={a: 1}, b=nil>  (a POSITIONAL Hash)
```

`keyword_init` is also a property of the class every SUBCLASS shares
(`class K2 < K` with `K = Struct.new(:a, :b, keyword_init: true)` takes
keywords), but the analyzer records `kw_init` only on the class whose
`Struct.new(...)` spelled it: a probe with `K2.new(a: 1, b: 2)` still hit the
positional refusal, which is why the emitter walks the parent chain itself
(`cr_struct_kw_init`).

## Probe: the class-side spelling

```
def initialize(*, @pid : Int64, @name : String, @status : String)
```
The bare `*` forces Crystal's keyword form -- the same spelling the Data
constructor below it already emits -- and `Session.new(pid: 123_i64, ...)`
compiles and answers CRuby's four lines byte-for-byte. With a member a site
omits, `def initialize(*, @a : Int64? = nil, @b : Int64? = nil)` answers
`K.new`, `K.new(a: 1)` and `K.new(b: 5)` exactly as CRuby does (a probe over
`p K.new(a: 1, b: 2).to_a`, `K.new.a`, `K.new(b: 5).b`, `p K.new`).

## Measured: the call-site lift

The refusal is lifted for exactly one literal symbol-keyed keyword hash whose
every key names a member (`cr_arg_static_index_miss` aside, below); a `**h`
spread, a computed key, a non-member key and any positional list keep a named
refusal, and a zero-argument call needs `cr_struct_short_ctor` (otherwise the
emitted `K.new` cannot compile). `cr_struct_short_ctor` gained the keyword arm:
a literal keyword list that omits a member is the short shape for a kw class, and
a keyword list no longer counts as the positional shape (the first version let
the positional counter fire on a keyword list and made `test_struct_kw`'s
all-members site nilable; the emitted signature caught it).

## Measured: an exposure the lift revealed

`test_struct_member_array_literal_element` builds `Timing.new(lines: 4,
clock_hz: [7, 8][5])` -- a Data member argument Ruby answers nil for, which the
emitter spells as a raising `[7_i64, 8_i64][5_i64]` (a hidden divergence that
existed before this rung; nothing had emitted it). Rather than ship a wrong
answer, both the Data and the Struct keyword arms now refuse a member argument
that is a literal array read at a literal out-of-range index
(`cr_arg_static_index_miss`: every element a side-effect-free literal), so the
program keeps its REFUSED status at a later seam. The nil-extension element model
is the rung that would spell the nil and turn it into a PASS.

`test_struct_keyword_init_inspect` moves REFUSED -> BUILDFAIL: its `K.keyword_init?`
is now the next seam, and a hand-patch shows `keyword_init?` alone is not enough
(`K.inspect`/`K.to_s` must render `K(keyword_init: true)` for a kw class), so the
class-value rendering rung owns it.

## Result

Manifest delta is exactly 4 programs, all previously REFUSED and now emitted (no
already-emitted program's hash changed; the Data gate flipped nothing):

| program | before | after |
| --- | --- | --- |
| `test_struct_kw` | REFUSED | **PASS** |
| `test_struct_inherit` | REFUSED | **PASS** |
| `test_reader_override_struct_member` | REFUSED | **PASS** |
| `test_struct_keyword_init_inspect` | REFUSED | BUILDFAIL |

The 492-program struct/Data family re-ran with no other status change and no
PASS regression (70 PASS / 10 BUILDFAIL / 1 DIFF / 411 REFUSED; the DIFF is
iteration 27's already-owed `test_boxed_comparable_builtin_default` row).
